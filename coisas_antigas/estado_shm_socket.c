#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <semaphore.h>
#include <arpa/inet.h>

#define NUM_MUN 5
#define COTA_INICIAL 50

typedef struct {
    int id;
    int vacinas;
    int consultas;
    int vacinas_lim;
    int consultas_lim;
    int pessoas;
    int extras_intermunicipais;
} MunicipioSHM;

typedef struct {
    sem_t lock;
    int estado_id;
    MunicipioSHM municipios[NUM_MUN];
} EstadoSHM;

static void sigchld_handler(int sig) {
    (void)sig;
    int saved_errno = errno;
    while (waitpid(-1, NULL, WNOHANG) > 0) {
    }
    errno = saved_errno;
}

static void trim_newline(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[--n] = '\0';
    }
}

static void to_upper(char *s) {
    for (; *s; ++s) {
        *s = (char)toupper((unsigned char)*s);
    }
}

static void inicializar_dados_shm(EstadoSHM *shm, int estado_id) {
    shm->estado_id = estado_id;
    for (int i = 0; i < NUM_MUN; i++) {
        shm->municipios[i].id = i + 1;
        shm->municipios[i].vacinas = 0;
        shm->municipios[i].consultas = 0;
        shm->municipios[i].vacinas_lim = COTA_INICIAL;
        shm->municipios[i].consultas_lim = COTA_INICIAL;
        shm->municipios[i].pessoas = 0;
        shm->municipios[i].extras_intermunicipais = 0;
    }
}

static EstadoSHM *abrir_shm(int estado_id, int *fd_out, char *nome_out, size_t tam_nome) {
    snprintf(nome_out, tam_nome, "/sus_estado_%d", estado_id);
    int fd = shm_open(nome_out, O_CREAT | O_RDWR, 0666);
    if (fd < 0) {
        perror("shm_open");
        return NULL;
    }

    if (ftruncate(fd, (off_t)sizeof(EstadoSHM)) < 0) {
        perror("ftruncate");
        close(fd);
        return NULL;
    }

    void *ptr = mmap(NULL, sizeof(EstadoSHM), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return NULL;
    }

    EstadoSHM *shm = (EstadoSHM *)ptr;
    if (sem_init(&shm->lock, 1, 1) < 0) {
        perror("sem_init");
        munmap(ptr, sizeof(EstadoSHM));
        close(fd);
        return NULL;
    }

    sem_wait(&shm->lock);
    inicializar_dados_shm(shm, estado_id);
    sem_post(&shm->lock);

    *fd_out = fd;
    return shm;
}

static void montar_status(char *out, size_t tam, EstadoSHM *shm) {
    MunicipioSHM *m = shm->municipios;
    snprintf(out, tam,
             "STATUS|ESTADO=%d|M1=V:%d/%d,C:%d/%d|M2=V:%d/%d,C:%d/%d|M3=V:%d/%d,C:%d/%d|M4=V:%d/%d,C:%d/%d|M5=V:%d/%d,C:%d/%d\n",
             shm->estado_id,
             m[0].vacinas, m[0].vacinas_lim, m[0].consultas, m[0].consultas_lim,
             m[1].vacinas, m[1].vacinas_lim, m[1].consultas, m[1].consultas_lim,
             m[2].vacinas, m[2].vacinas_lim, m[2].consultas, m[2].consultas_lim,
             m[3].vacinas, m[3].vacinas_lim, m[3].consultas, m[3].consultas_lim,
             m[4].vacinas, m[4].vacinas_lim, m[4].consultas, m[4].consultas_lim);
}

static void processar_comando(const char *linha, char *resp, size_t tam_resp, EstadoSHM *shm) {
    char copia[512];
    snprintf(copia, sizeof(copia), "%s", linha);
    trim_newline(copia);

    int estado_id = shm->estado_id;
    if (copia[0] == '\0') {
        snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Comando vazio\n", estado_id);
        return;
    }

    char *cmd = strtok(copia, "|");
    if (!cmd) {
        snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Comando invalido\n", estado_id);
        return;
    }
    to_upper(cmd);

    sem_wait(&shm->lock);

    if (strcmp(cmd, "STATUS") == 0) {
        montar_status(resp, tam_resp, shm);
        sem_post(&shm->lock);
        return;
    }

    if (strcmp(cmd, "RESET") == 0) {
        inicializar_dados_shm(shm, estado_id);
        snprintf(resp, tam_resp, "OK|ESTADO=%d|MSG=Cotas e contadores dos 5 municipios reiniciados\n", estado_id);
        sem_post(&shm->lock);
        return;
    }

    if (strcmp(cmd, "ESGOTAR") == 0) {
        char *p_mun = strtok(NULL, "|");
        char *p_tipo = strtok(NULL, "|");
        if (!p_mun || !p_tipo) {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Uso: ESGOTAR|<1..5>|<VACINA|CONSULTA>\n", estado_id);
            sem_post(&shm->lock);
            return;
        }
        int mun = atoi(p_mun);
        char tipo[32];
        snprintf(tipo, sizeof(tipo), "%s", p_tipo);
        to_upper(tipo);

        if (mun < 1 || mun > NUM_MUN) {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Municipio invalido (use 1 a 5)\n", estado_id);
            sem_post(&shm->lock);
            return;
        }
        MunicipioSHM *alvo = &shm->municipios[mun - 1];
        if (strcmp(tipo, "VACINA") == 0) {
            alvo->vacinas = alvo->vacinas_lim;
            snprintf(resp, tam_resp,
                     "OK|ESTADO=%d|MUN=%d|TIPO=VACINA|VACINAS=%d/%d|MSG=Vacinas esgotadas no municipio %d\n",
                     estado_id, mun, alvo->vacinas, alvo->vacinas_lim, mun);
        } else if (strcmp(tipo, "CONSULTA") == 0) {
            alvo->consultas = alvo->consultas_lim;
            snprintf(resp, tam_resp,
                     "OK|ESTADO=%d|MUN=%d|TIPO=CONSULTA|CONSULTAS=%d/%d|MSG=Consultas esgotadas no municipio %d\n",
                     estado_id, mun, alvo->consultas, alvo->consultas_lim, mun);
        } else {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Tipo invalido (use VACINA ou CONSULTA)\n", estado_id);
        }
        sem_post(&shm->lock);
        return;
    }

    if (strcmp(cmd, "ATENDER") == 0) {
        char *p_mun = strtok(NULL, "|");
        char *p_tipo = strtok(NULL, "|");
        char *p_orig = strtok(NULL, "|");
        if (!p_mun || !p_tipo) {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Uso: ATENDER|<1..5>|<VACINA|CONSULTA>|<mun_origem>\n", estado_id);
            sem_post(&shm->lock);
            return;
        }

        int mun = atoi(p_mun);
        int origem = p_orig ? atoi(p_orig) : mun;
        char tipo[32];
        snprintf(tipo, sizeof(tipo), "%s", p_tipo);
        to_upper(tipo);

        if (mun < 1 || mun > NUM_MUN) {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Municipio de destino invalido (use 1 a 5)\n", estado_id);
            sem_post(&shm->lock);
            return;
        }

        MunicipioSHM *alvo = &shm->municipios[mun - 1];
        int vem_de_outro = (origem != mun) ? 1 : 0;

        if (strcmp(tipo, "VACINA") == 0) {
            int expandiu = 0;
            if (alvo->vacinas >= alvo->vacinas_lim) {
                if (vem_de_outro) {
                    alvo->vacinas_lim += 1;
                    alvo->extras_intermunicipais += 1;
                    expandiu = 1;
                } else {
                    snprintf(resp, tam_resp,
                             "ESGOTADO|ESTADO=%d|MUN=%d|TIPO=VACINA|VACINAS=%d/%d|CONSULTAS=%d/%d|MSG=Nao e possivel utilizar VACINA no municipio %d: servico esgotado\n",
                             estado_id, mun, alvo->vacinas, alvo->vacinas_lim, alvo->consultas, alvo->consultas_lim, mun);
                    sem_post(&shm->lock);
                    return;
                }
            }
            alvo->vacinas += 1;
            alvo->pessoas += 1;
            char extra[160] = "";
            if (expandiu) {
                snprintf(extra, sizeof(extra),
                         " (capacidade aumentada dinamicamente para %d por paciente de outro municipio)",
                         alvo->vacinas_lim);
            }
            snprintf(resp, tam_resp,
                     "OK|ESTADO=%d|MUN=%d|ORIGEM=%d|TIPO=VACINA|VACINAS=%d/%d|CONSULTAS=%d/%d|MSG=Vacina realizada no municipio %d%s\n",
                     estado_id, mun, origem, alvo->vacinas, alvo->vacinas_lim,
                     alvo->consultas, alvo->consultas_lim, mun, extra);
            sem_post(&shm->lock);
            return;
        }

        if (strcmp(tipo, "CONSULTA") == 0) {
            int expandiu = 0;
            if (alvo->consultas >= alvo->consultas_lim) {
                if (vem_de_outro) {
                    alvo->consultas_lim += 1;
                    alvo->extras_intermunicipais += 1;
                    expandiu = 1;
                } else {
                    snprintf(resp, tam_resp,
                             "ESGOTADO|ESTADO=%d|MUN=%d|TIPO=CONSULTA|VACINAS=%d/%d|CONSULTAS=%d/%d|MSG=Nao e possivel utilizar CONSULTA no municipio %d: servico esgotado\n",
                             estado_id, mun, alvo->vacinas, alvo->vacinas_lim, alvo->consultas, alvo->consultas_lim, mun);
                    sem_post(&shm->lock);
                    return;
                }
            }
            alvo->consultas += 1;
            alvo->pessoas += 1;
            char extra[160] = "";
            if (expandiu) {
                snprintf(extra, sizeof(extra),
                         " (capacidade aumentada dinamicamente para %d por paciente de outro municipio)",
                         alvo->consultas_lim);
            }
            snprintf(resp, tam_resp,
                     "OK|ESTADO=%d|MUN=%d|ORIGEM=%d|TIPO=CONSULTA|VACINAS=%d/%d|CONSULTAS=%d/%d|MSG=Consulta realizada no municipio %d%s\n",
                     estado_id, mun, origem, alvo->vacinas, alvo->vacinas_lim,
                     alvo->consultas, alvo->consultas_lim, mun, extra);
            sem_post(&shm->lock);
            return;
        }

        snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Tipo invalido (use VACINA ou CONSULTA)\n", estado_id);
        sem_post(&shm->lock);
        return;
    }

    snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Comando desconhecido (%s)\n", estado_id, cmd);
    sem_post(&shm->lock);
}

int main(int argc, char *argv[]) {
    int estado_id = (argc > 1) ? atoi(argv[1]) : 1;
    int porta = (argc > 2) ? atoi(argv[2]) : 9000;

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGCHLD, &sa, NULL);

    int shm_fd = -1;
    char shm_nome[64];
    EstadoSHM *shm = abrir_shm(estado_id, &shm_fd, shm_nome, sizeof(shm_nome));
    if (!shm) {
        return 1;
    }

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((uint16_t)porta);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(srv);
        return 1;
    }

    if (listen(srv, 64) < 0) {
        perror("listen");
        close(srv);
        return 1;
    }

    printf("[ESTADO %d | PID %d] SHM %s ativa | Aguardando Federacao na porta %d (5 municipios: 1..5)...\n",
           estado_id, getpid(), shm_nome, porta);
    fflush(stdout);

    while (1) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            continue;
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            close(cli);
            continue;
        }

        if (pid == 0) {
            close(srv);
            char buf[512];
            ssize_t n = recv(cli, buf, sizeof(buf) - 1, 0);
            if (n > 0) {
                buf[n] = '\0';
                char resp[1024];
                processar_comando(buf, resp, sizeof(resp), shm);
                printf("[ESTADO %d | FILHO %d] Recebido: %s", estado_id, getpid(), buf);
                if (buf[n - 1] != '\n') printf("\n");
                printf("[ESTADO %d | FILHO %d] Enviado : %s", estado_id, getpid(), resp);
                fflush(stdout);
                send(cli, resp, strlen(resp), 0);
            }
            close(cli);
            _exit(0);
        }

        close(cli);
    }

    close(srv);
    return 0;
}