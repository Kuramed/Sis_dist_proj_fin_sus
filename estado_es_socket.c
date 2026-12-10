#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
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

#define NUM_MUN 10
#define COTA_INICIAL 50
#define INF 1000000000

typedef struct {
    int id;
    char nome[32];
    int vacinas;
    int consultas;
    int vacinas_lim;
    int consultas_lim;
    int pessoas;
    int extras_intermunicipais;
    int debito_vacinas_prox_mes;
    int debito_consultas_prox_mes;
} MunicipioSHM;

typedef struct {
    sem_t lock;
    int estado_id;
    char estado_nome[32];
    int grafo[NUM_MUN][NUM_MUN];
    MunicipioSHM municipios[NUM_MUN];
} EstadoSHM;

static const char *NOMES_ES[NUM_MUN] = {
    "Vitoria",
    "Vila Velha",
    "Serra",
    "Cariacica",
    "Guarapari",
    "Aracruz",
    "Linhares",
    "Colatina",
    "Cachoeiro de Itapemirim",
    "Sao Mateus"
};

static uint64_t hash_paciente_43bits(uint32_t cpf) {
    uint64_t x = (uint64_t)cpf * 11400714819323198485ULL;
    x ^= (x >> 33);
    x *= 0xff51afd7ed558ccdULL;
    x ^= (x >> 33);
    return x & ((1ULL << 43) - 1ULL);
}

static uint64_t montar_id64(uint64_t id43, uint32_t estado5, uint32_t mun16) {
    uint64_t p_id = (id43 & ((1ULL << 43) - 1ULL)) << 21;
    uint64_t p_est = ((uint64_t)(estado5 & 0x1FU)) << 16;
    uint64_t p_mun = (uint64_t)(mun16 & 0xFFFFU);
    return p_id | p_est | p_mun;
}

static int origem_pelo_penultimo_digito(uint32_t cpf) {
    return (int)(((cpf / 10U) % 10U) + 1U);
}

static int enviar_tudo(int sock, const char *buf, size_t len) {
    size_t total = 0;
    while (total < len) {
        ssize_t n = send(sock, buf + total, len - total, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        total += (size_t)n;
    }
    return 0;
}

static ssize_t receber_linha(int sock, char *buf, size_t max_len) {
    size_t total = 0;
    if (max_len == 0) return -1;

    while (total < max_len - 1) {
        char c;
        ssize_t n = recv(sock, &c, 1, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) break;
        buf[total++] = c;
        if (c == '\n') break;
    }
    buf[total] = '\0';
    return (ssize_t)total;
}

static void sigchld_handler(int sig) {
    (void)sig;
    int saved_errno = errno;
    while (waitpid(-1, NULL, WNOHANG) > 0) {
    }
    errno = saved_errno;
}

static void normalizar_linha_entrada(char *s) {
    for (size_t i = 0; s[i] != '\0'; i++) {
        if (s[i] == ';' || s[i] == ',') {
            s[i] = '|';
        }
    }

    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' ||
                       s[len - 1] == ' '  || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }

    size_t inicio = 0;
    while (s[inicio] == ' ' || s[inicio] == '\t') {
        inicio++;
    }
    if (inicio > 0) {
        memmove(s, s + inicio, strlen(s + inicio) + 1);
    }
}

static char *limpar_token(char *tok) {
    if (!tok) return NULL;
    while (*tok == ' ' || *tok == '\t') tok++;
    size_t len = strlen(tok);
    while (len > 0 && (tok[len - 1] == ' ' || tok[len - 1] == '\t')) {
        tok[--len] = '\0';
    }
    return tok;
}

static void to_upper(char *s) {
    if (!s) return;
    for (; *s; ++s) {
        *s = (char)toupper((unsigned char)*s);
    }
}

static void adicionar_aresta(int grafo[NUM_MUN][NUM_MUN], int u, int v, int dist) {
    int i = u - 1;
    int j = v - 1;
    if (i >= 0 && i < NUM_MUN && j >= 0 && j < NUM_MUN && i != j) {
        grafo[i][j] = dist;
        grafo[j][i] = dist;
    }
}

static void inicializar_grafo_es(int grafo[NUM_MUN][NUM_MUN]) {
    for (int i = 0; i < NUM_MUN; i++) {
        for (int j = 0; j < NUM_MUN; j++) {
            grafo[i][j] = (i == j) ? 0 : INF;
        }
    }

    adicionar_aresta(grafo, 1, 2, 8);   
    adicionar_aresta(grafo, 1, 3, 22);   
    adicionar_aresta(grafo, 1, 4, 14);   
    adicionar_aresta(grafo, 2, 4, 16);  
    adicionar_aresta(grafo, 2, 5, 48);  
    adicionar_aresta(grafo, 3, 4, 20);   
    adicionar_aresta(grafo, 3, 6, 58);  
    adicionar_aresta(grafo, 4, 8, 115);  
    adicionar_aresta(grafo, 4, 9, 132);  
    adicionar_aresta(grafo, 5, 9, 95);   
    adicionar_aresta(grafo, 6, 7, 72);   
    adicionar_aresta(grafo, 6, 8, 92);  
    adicionar_aresta(grafo, 7, 8, 85);  
    adicionar_aresta(grafo, 7, 10, 112); 
    adicionar_aresta(grafo, 8, 10, 165); 
}

static void inicializar_dados_shm(EstadoSHM *shm, int estado_id) {
    shm->estado_id = estado_id;
    snprintf(shm->estado_nome, sizeof(shm->estado_nome), "Espirito Santo");
    inicializar_grafo_es(shm->grafo);

    for (int i = 0; i < NUM_MUN; i++) {
        shm->municipios[i].id = i + 1;
        snprintf(shm->municipios[i].nome, sizeof(shm->municipios[i].nome), "%s", NOMES_ES[i]);
        shm->municipios[i].vacinas = 0;
        shm->municipios[i].consultas = 0;
        shm->municipios[i].vacinas_lim = COTA_INICIAL;
        shm->municipios[i].consultas_lim = COTA_INICIAL;
        shm->municipios[i].pessoas = 0;
        shm->municipios[i].extras_intermunicipais = 0;
        shm->municipios[i].debito_vacinas_prox_mes = 0;
        shm->municipios[i].debito_consultas_prox_mes = 0;
    }
}

static void aplicar_virada_mes(EstadoSHM *shm) {
    for (int i = 0; i < NUM_MUN; i++) {
        MunicipioSHM *m = &shm->municipios[i];
        int nova_cota_v = COTA_INICIAL - m->debito_vacinas_prox_mes;
        int nova_cota_c = COTA_INICIAL - m->debito_consultas_prox_mes;

        m->vacinas_lim = (nova_cota_v > 0) ? nova_cota_v : 0;
        m->consultas_lim = (nova_cota_c > 0) ? nova_cota_c : 0;
        m->vacinas = 0;
        m->consultas = 0;
        m->pessoas = 0;
        m->extras_intermunicipais = 0;
        m->debito_vacinas_prox_mes = 0;
        m->debito_consultas_prox_mes = 0;
    }
}

static void imprimir_tabela_estado(const EstadoSHM *shm) {
    printf("\n+----+--------------------------+-----------+-----------+-----------------------+\n");
    printf("| ID | Municipio (ES)           | Vacinas   | Consultas | Situacao              |\n");
    printf("+----+--------------------------+-----------+-----------+-----------------------+\n");

    for (int i = 0; i < NUM_MUN; i++) {
        const MunicipioSHM *m = &shm->municipios[i];
        char vac_str[16];
        char con_str[16];
        const char *status_str = "Disponivel";

        snprintf(vac_str, sizeof(vac_str), "%d/%d", m->vacinas, m->vacinas_lim);
        snprintf(con_str, sizeof(con_str), "%d/%d", m->consultas, m->consultas_lim);

        int vac_esg = (m->vacinas >= m->vacinas_lim);
        int con_esg = (m->consultas >= m->consultas_lim);
        if (vac_esg && con_esg) {
            status_str = "V e C Esgotados";
        } else if (vac_esg) {
            status_str = "Vacina Esgotada";
        } else if (con_esg) {
            status_str = "Consulta Esgotada";
        }

        printf("| %2d | %-24s | %-9s | %-9s | %-21s |\n",
               m->id, m->nome, vac_str, con_str, status_str);
    }

    printf("+----+--------------------------+-----------+-----------+-----------------------+\n");
    fflush(stdout);
}

static EstadoSHM *abrir_shm(int estado_id, int *fd_out, char *nome_out, size_t tam_nome) {
    snprintf(nome_out, tam_nome, "/sus_es_%d", estado_id);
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

static int buscar_municipio_mais_proximo(const EstadoSHM *shm, int origem_mun,
                                         const char *tipo, int *dist_out) {
    int src = origem_mun - 1;
    int dist[NUM_MUN];
    int visitado[NUM_MUN];

    for (int i = 0; i < NUM_MUN; i++) {
        dist[i] = INF;
        visitado[i] = 0;
    }
    dist[src] = 0;

    for (int passo = 0; passo < NUM_MUN; passo++) {
        int u = -1;
        int menor = INF;
        for (int i = 0; i < NUM_MUN; i++) {
            if (!visitado[i] && dist[i] < menor) {
                menor = dist[i];
                u = i;
            }
        }
        if (u == -1) break;
        visitado[u] = 1;

        for (int v = 0; v < NUM_MUN; v++) {
            int peso = shm->grafo[u][v];
            if (!visitado[v] && peso < INF && dist[u] + peso < dist[v]) {
                dist[v] = dist[u] + peso;
            }
        }
    }

    int melhor_mun = -1;
    int melhor_dist = INF;

    for (int i = 0; i < NUM_MUN; i++) {
        if (i == src || dist[i] >= INF) continue;
        const MunicipioSHM *cand = &shm->municipios[i];
        int tem_saldo = 0;
        if (strcmp(tipo, "VACINA") == 0) {
            tem_saldo = (cand->vacinas < cand->vacinas_lim) ? 1 : 0;
        } else if (strcmp(tipo, "CONSULTA") == 0) {
            tem_saldo = (cand->consultas < cand->consultas_lim) ? 1 : 0;
        }

        if (tem_saldo && dist[i] < melhor_dist) {
            melhor_dist = dist[i];
            melhor_mun = cand->id;
        }
    }

    if (melhor_mun != -1 && dist_out) {
        *dist_out = melhor_dist;
    }
    return melhor_mun;
}

static void montar_status(char *out, size_t tam, const EstadoSHM *shm) {
    const MunicipioSHM *m = shm->municipios;
    snprintf(out, tam,
             "STATUS|ESTADO=%d|UF=ES|M1=%s(V:%d/%d,C:%d/%d)|M2=%s(V:%d/%d,C:%d/%d)|M3=%s(V:%d/%d,C:%d/%d)|M4=%s(V:%d/%d,C:%d/%d)|M5=%s(V:%d/%d,C:%d/%d)|M6=%s(V:%d/%d,C:%d/%d)|M7=%s(V:%d/%d,C:%d/%d)|M8=%s(V:%d/%d,C:%d/%d)|M9=%s(V:%d/%d,C:%d/%d)|M10=%s(V:%d/%d,C:%d/%d)\n",
             shm->estado_id,
             m[0].nome, m[0].vacinas, m[0].vacinas_lim, m[0].consultas, m[0].consultas_lim,
             m[1].nome, m[1].vacinas, m[1].vacinas_lim, m[1].consultas, m[1].consultas_lim,
             m[2].nome, m[2].vacinas, m[2].vacinas_lim, m[2].consultas, m[2].consultas_lim,
             m[3].nome, m[3].vacinas, m[3].vacinas_lim, m[3].consultas, m[3].consultas_lim,
             m[4].nome, m[4].vacinas, m[4].vacinas_lim, m[4].consultas, m[4].consultas_lim,
             m[5].nome, m[5].vacinas, m[5].vacinas_lim, m[5].consultas, m[5].consultas_lim,
             m[6].nome, m[6].vacinas, m[6].vacinas_lim, m[6].consultas, m[6].consultas_lim,
             m[7].nome, m[7].vacinas, m[7].vacinas_lim, m[7].consultas, m[7].consultas_lim,
             m[8].nome, m[8].vacinas, m[8].vacinas_lim, m[8].consultas, m[8].consultas_lim,
             m[9].nome, m[9].vacinas, m[9].vacinas_lim, m[9].consultas, m[9].consultas_lim);
}

static void responder_esgotado_com_grafo(char *resp, size_t tam_resp, const EstadoSHM *shm,
                                         int mun, const char *tipo, uint64_t id64) {
    const MunicipioSHM *alvo = &shm->municipios[mun - 1];
    int dist_prox = 0;
    int prox_mun = buscar_municipio_mais_proximo(shm, mun, tipo, &dist_prox);

    if (prox_mun != -1) {
        const MunicipioSHM *prox = &shm->municipios[prox_mun - 1];
        snprintf(resp, tam_resp,
                 "ESGOTADO|ID64=0x%016" PRIX64 "|ESTADO=%d|UF=ES|MUN=%d(%s)|TIPO=%s|VACINAS=%d/%d|CONSULTAS=%d/%d|PROXIMO_MUN=%d(%s)|DIST_KM=%d|MSG=Nao e possivel utilizar %s em %s (%d): servico esgotado. Municipio mais proximo com %s disponivel: %s (%d), distancia %d km\n",
                 id64, shm->estado_id, mun, alvo->nome, tipo,
                 alvo->vacinas, alvo->vacinas_lim,
                 alvo->consultas, alvo->consultas_lim,
                 prox_mun, prox->nome, dist_prox,
                 tipo, alvo->nome, mun, tipo, prox->nome, prox_mun, dist_prox);
    } else {
        snprintf(resp, tam_resp,
                 "ESGOTADO|ID64=0x%016" PRIX64 "|ESTADO=%d|UF=ES|MUN=%d(%s)|TIPO=%s|VACINAS=%d/%d|CONSULTAS=%d/%d|PROXIMO_MUN=NENHUM|MSG=Nao e possivel utilizar %s em %s (%d): servico esgotado e nenhum municipio com saldo encontrado no grafo\n",
                 id64, shm->estado_id, mun, alvo->nome, tipo,
                 alvo->vacinas, alvo->vacinas_lim,
                 alvo->consultas, alvo->consultas_lim,
                 tipo, alvo->nome, mun);
    }
}

static void processar_comando_e_logar(const char *linha, char *resp, size_t tam_resp,
                                      EstadoSHM *shm, pid_t filho_pid) {
    char copia[512];
    snprintf(copia, sizeof(copia), "%s", linha);
    normalizar_linha_entrada(copia);

    int estado_id = shm->estado_id;
    if (copia[0] == '\0') {
        snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Comando vazio\n", estado_id);
        return;
    }

    char cmd_orig[512];
    snprintf(cmd_orig, sizeof(cmd_orig), "%s", copia);

    char *cmd = limpar_token(strtok(copia, "|"));
    if (!cmd || cmd[0] == '\0') {
        snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Comando invalido\n", estado_id);
        return;
    }
    to_upper(cmd);

    sem_wait(&shm->lock);

    if (strcmp(cmd, "STATUS") == 0) {
        montar_status(resp, tam_resp, shm);
    } else if (strcmp(cmd, "RESET") == 0) {
        inicializar_dados_shm(shm, estado_id);
        snprintf(resp, tam_resp,
                 "OK|ESTADO=%d|UF=ES|MSG=Cotas, grafo e contadores dos 10 municipios do Espirito Santo reiniciados\n",
                 estado_id);
    } else if (strcmp(cmd, "VIRADA_MES") == 0) {
        aplicar_virada_mes(shm);
        snprintf(resp, tam_resp,
                 "OK|ESTADO=%d|UF=ES|MSG=Virada de mes aplicada: debitos intermunicipais descontados das cotas de origem\n",
                 estado_id);
    } else if (strcmp(cmd, "ESGOTAR") == 0) {
        char *p_mun = limpar_token(strtok(NULL, "|"));
        char *p_tipo = limpar_token(strtok(NULL, "|"));
        if (!p_mun || !p_tipo || p_mun[0] == '\0' || p_tipo[0] == '\0') {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Uso: ESGOTAR|<1..10>|<VACINA|CONSULTA>\n", estado_id);
        } else {
            int mun = atoi(p_mun);
            char tipo[32];
            snprintf(tipo, sizeof(tipo), "%s", p_tipo);
            to_upper(tipo);

            if (mun < 1 || mun > NUM_MUN) {
                snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Municipio invalido (use 1 a 10)\n", estado_id);
            } else {
                MunicipioSHM *alvo = &shm->municipios[mun - 1];
                if (strcmp(tipo, "VACINA") == 0) {
                    alvo->vacinas = alvo->vacinas_lim;
                    snprintf(resp, tam_resp,
                             "OK|ESTADO=%d|MUN=%d(%s)|TIPO=VACINA|VACINAS=%d/%d|MSG=Vacinas esgotadas em %s (%d)\n",
                             estado_id, mun, alvo->nome, alvo->vacinas, alvo->vacinas_lim, alvo->nome, mun);
                } else if (strcmp(tipo, "CONSULTA") == 0) {
                    alvo->consultas = alvo->consultas_lim;
                    snprintf(resp, tam_resp,
                             "OK|ESTADO=%d|MUN=%d(%s)|TIPO=CONSULTA|CONSULTAS=%d/%d|MSG=Consultas esgotadas em %s (%d)\n",
                             estado_id, mun, alvo->nome, alvo->consultas, alvo->consultas_lim, alvo->nome, mun);
                } else {
                    snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Tipo invalido (use VACINA ou CONSULTA)\n", estado_id);
                }
            }
        }
    } else if (strcmp(cmd, "ATENDER") == 0) {
        char *p_mun = limpar_token(strtok(NULL, "|"));
        char *p_tipo = limpar_token(strtok(NULL, "|"));
        char *p_orig = limpar_token(strtok(NULL, "|"));
        char *p_cpf = limpar_token(strtok(NULL, "|"));

        if (!p_mun || !p_tipo || p_mun[0] == '\0' || p_tipo[0] == '\0') {
            snprintf(resp, tam_resp,
                     "ERRO|ESTADO=%d|MSG=Uso: ATENDER|<1..10>|<VACINA|CONSULTA>|<origem_ou_AUTO>|<cpf>\n",
                     estado_id);
        } else {
            int mun = atoi(p_mun);
            uint32_t cpf = (p_cpf && p_cpf[0] != '\0') ? (uint32_t)strtoul(p_cpf, NULL, 10) : 123456789U;
            int origem;
            if (p_orig && p_orig[0] != '\0') {
                char orig_upper[32];
                snprintf(orig_upper, sizeof(orig_upper), "%s", p_orig);
                to_upper(orig_upper);
                if (strcmp(orig_upper, "AUTO") == 0) {
                    origem = origem_pelo_penultimo_digito(cpf);
                } else {
                    origem = atoi(p_orig);
                }
            } else {
                origem = origem_pelo_penultimo_digito(cpf);
            }

            char tipo[32];
            snprintf(tipo, sizeof(tipo), "%s", p_tipo);
            to_upper(tipo);

            if (mun < 1 || mun > NUM_MUN || origem < 1 || origem > NUM_MUN) {
                snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Municipio de destino ou origem invalido (use 1 a 10)\n", estado_id);
            } else {
                MunicipioSHM *alvo = &shm->municipios[mun - 1];
                MunicipioSHM *orig_m = &shm->municipios[origem - 1];
                int vem_de_outro = (origem != mun) ? 1 : 0;

                uint64_t id43 = hash_paciente_43bits(cpf);
                uint64_t id64 = montar_id64(id43, (uint32_t)estado_id, (uint32_t)mun);

                if (strcmp(tipo, "VACINA") == 0) {
                    int expandiu = 0;
                    if (alvo->vacinas >= alvo->vacinas_lim) {
                        if (vem_de_outro) {
                            alvo->vacinas_lim += 1;
                            alvo->extras_intermunicipais += 1;
                            expandiu = 1;
                        } else {
                            responder_esgotado_com_grafo(resp, tam_resp, shm, mun, "VACINA", id64);
                            goto logar_e_liberar;
                        }
                    }
                    alvo->vacinas += 1;
                    alvo->pessoas += 1;

                    char extra[220] = "";
                    if (vem_de_outro) {
                        orig_m->debito_vacinas_prox_mes += 1;
                        if (expandiu) {
                            snprintf(extra, sizeof(extra),
                                     " (capacidade aumentada dinamicamente para %d; debito prox. mes em %s: -%d)",
                                     alvo->vacinas_lim, orig_m->nome, orig_m->debito_vacinas_prox_mes);
                        } else {
                            snprintf(extra, sizeof(extra),
                                     " (debito prox. mes em %s: -%d)",
                                     orig_m->nome, orig_m->debito_vacinas_prox_mes);
                        }
                    }
                    snprintf(resp, tam_resp,
                             "OK|ID64=0x%016" PRIX64 "(ID43=%" PRIu64 ",E=%d,M=%d)|ESTADO=%d|UF=ES|MUN=%d(%s)|ORIGEM=%d(%s)|TIPO=VACINA|VACINAS=%d/%d|CONSULTAS=%d/%d|MSG=Vacina realizada em %s (%d)%s\n",
                             id64, id43, estado_id, mun,
                             estado_id, mun, alvo->nome, origem, orig_m->nome,
                             alvo->vacinas, alvo->vacinas_lim,
                             alvo->consultas, alvo->consultas_lim,
                             alvo->nome, mun, extra);
                } else if (strcmp(tipo, "CONSULTA") == 0) {
                    int expandiu = 0;
                    if (alvo->consultas >= alvo->consultas_lim) {
                        if (vem_de_outro) {
                            alvo->consultas_lim += 1;
                            alvo->extras_intermunicipais += 1;
                            expandiu = 1;
                        } else {
                            responder_esgotado_com_grafo(resp, tam_resp, shm, mun, "CONSULTA", id64);
                            goto logar_e_liberar;
                        }
                    }
                    alvo->consultas += 1;
                    alvo->pessoas += 1;

                    char extra[220] = "";
                    if (vem_de_outro) {
                        orig_m->debito_consultas_prox_mes += 1;
                        if (expandiu) {
                            snprintf(extra, sizeof(extra),
                                     " (capacidade aumentada dinamicamente para %d; debito prox. mes em %s: -%d)",
                                     alvo->consultas_lim, orig_m->nome, orig_m->debito_consultas_prox_mes);
                        } else {
                            snprintf(extra, sizeof(extra),
                                     " (debito prox. mes em %s: -%d)",
                                     orig_m->nome, orig_m->debito_consultas_prox_mes);
                        }
                    }
                    snprintf(resp, tam_resp,
                             "OK|ID64=0x%016" PRIX64 "(ID43=%" PRIu64 ",E=%d,M=%d)|ESTADO=%d|UF=ES|MUN=%d(%s)|ORIGEM=%d(%s)|TIPO=CONSULTA|VACINAS=%d/%d|CONSULTAS=%d/%d|MSG=Consulta realizada em %s (%d)%s\n",
                             id64, id43, estado_id, mun,
                             estado_id, mun, alvo->nome, origem, orig_m->nome,
                             alvo->vacinas, alvo->vacinas_lim,
                             alvo->consultas, alvo->consultas_lim,
                             alvo->nome, mun, extra);
                } else {
                    snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Tipo invalido (use VACINA ou CONSULTA)\n", estado_id);
                }
            }
        }
    } else {
        snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Comando desconhecido (%s)\n", estado_id, cmd);
    }

logar_e_liberar:
    printf("\n[ESTADO %d - ES | FILHO %d] CMD : %s\n", estado_id, filho_pid, cmd_orig);
    printf("[ESTADO %d - ES | FILHO %d] RESP: %s", estado_id, filho_pid, resp);
    imprimir_tabela_estado(shm);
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

    printf("[ESTADO %d - ES | PID %d] SHM %s ativa | Aguardando Federacao na porta %d...\n",
           estado_id, getpid(), shm_nome, porta);
    sem_wait(&shm->lock);
    imprimir_tabela_estado(shm);
    sem_post(&shm->lock);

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
            ssize_t n = receber_linha(cli, buf, sizeof(buf));
            if (n > 0) {
                char resp[2048];
                processar_comando_e_logar(buf, resp, sizeof(resp), shm, getpid());
                enviar_tudo(cli, resp, strlen(resp));
            }
            close(cli);
            _exit(0);
        }

        close(cli);
    }

    close(srv);
    return 0;
}