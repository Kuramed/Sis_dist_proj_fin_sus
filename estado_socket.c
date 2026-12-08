#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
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
} Municipio;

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

static void inicializar_municipios(Municipio m[NUM_MUN]) {
    for (int i = 0; i < NUM_MUN; i++) {
        m[i].id = i + 1;
        m[i].vacinas = 0;
        m[i].consultas = 0;
        m[i].vacinas_lim = COTA_INICIAL;
        m[i].consultas_lim = COTA_INICIAL;
        m[i].pessoas = 0;
        m[i].extras_intermunicipais = 0;
    }
}

static void montar_status(char *out, size_t tam, int estado_id, Municipio m[NUM_MUN]) {
    snprintf(out, tam,
             "STATUS|ESTADO=%d|M1=V:%d/%d,C:%d/%d|M2=V:%d/%d,C:%d/%d|M3=V:%d/%d,C:%d/%d|M4=V:%d/%d,C:%d/%d|M5=V:%d/%d,C:%d/%d\n",
             estado_id,
             m[0].vacinas, m[0].vacinas_lim, m[0].consultas, m[0].consultas_lim,
             m[1].vacinas, m[1].vacinas_lim, m[1].consultas, m[1].consultas_lim,
             m[2].vacinas, m[2].vacinas_lim, m[2].consultas, m[2].consultas_lim,
             m[3].vacinas, m[3].vacinas_lim, m[3].consultas, m[3].consultas_lim,
             m[4].vacinas, m[4].vacinas_lim, m[4].consultas, m[4].consultas_lim);
}

static void processar_comando(const char *linha, char *resp, size_t tam_resp,
                              int estado_id, Municipio m[NUM_MUN]) {
    char copia[512];
    snprintf(copia, sizeof(copia), "%s", linha);
    trim_newline(copia);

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

    if (strcmp(cmd, "STATUS") == 0) {
        montar_status(resp, tam_resp, estado_id, m);
        return;
    }

    if (strcmp(cmd, "RESET") == 0) {
        inicializar_municipios(m);
        snprintf(resp, tam_resp, "OK|ESTADO=%d|MSG=Cotas e contadores dos 5 municipios reiniciados\n", estado_id);
        return;
    }

    if (strcmp(cmd, "ESGOTAR") == 0) {
        char *p_mun = strtok(NULL, "|");
        char *p_tipo = strtok(NULL, "|");
        if (!p_mun || !p_tipo) {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Uso: ESGOTAR|<1..5>|<VACINA|CONSULTA>\n", estado_id);
            return;
        }
        int mun = atoi(p_mun);
        char tipo[32];
        snprintf(tipo, sizeof(tipo), "%s", p_tipo);
        to_upper(tipo);

        if (mun < 1 || mun > NUM_MUN) {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Municipio invalido (use 1 a 5)\n", estado_id);
            return;
        }
        Municipio *alvo = &m[mun - 1];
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
        return;
    }

    if (strcmp(cmd, "ATENDER") == 0) {
        char *p_mun = strtok(NULL, "|");
        char *p_tipo = strtok(NULL, "|");
        char *p_orig = strtok(NULL, "|");
        if (!p_mun || !p_tipo) {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Uso: ATENDER|<1..5>|<VACINA|CONSULTA>|<mun_origem>\n", estado_id);
            return;
        }

        int mun = atoi(p_mun);
        int origem = p_orig ? atoi(p_orig) : mun;
        char tipo[32];
        snprintf(tipo, sizeof(tipo), "%s", p_tipo);
        to_upper(tipo);

        if (mun < 1 || mun > NUM_MUN) {
            snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Municipio de destino invalido (use 1 a 5)\n", estado_id);
            return;
        }

        Municipio *alvo = &m[mun - 1];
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
                    return;
                }
            }
            alvo->vacinas += 1;
            alvo->pessoas += 1;
            snprintf(resp, tam_resp,
                     "OK|ESTADO=%d|MUN=%d|ORIGEM=%d|TIPO=VACINA|VACINAS=%d/%d|CONSULTAS=%d/%d|MSG=Vacina realizada no municipio %d%s%d%s\n",
                     estado_id, mun, origem, alvo->vacinas, alvo->vacinas_lim,
                     alvo->consultas, alvo->consultas_lim, mun,
                     expandiu ? " (capacidade aumentada dinamicamente para " : "",
                     expandiu ? alvo->vacinas_lim : 0,
                     expandiu ? " por paciente de outro municipio)" : "");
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
                    return;
                }
            }
            alvo->consultas += 1;
            alvo->pessoas += 1;
            snprintf(resp, tam_resp,
                     "OK|ESTADO=%d|MUN=%d|ORIGEM=%d|TIPO=CONSULTA|VACINAS=%d/%d|CONSULTAS=%d/%d|MSG=Consulta realizada no municipio %d%s%d%s\n",
                     estado_id, mun, origem, alvo->vacinas, alvo->vacinas_lim,
                     alvo->consultas, alvo->consultas_lim, mun,
                     expandiu ? " (capacidade aumentada dinamicamente para " : "",
                     expandiu ? alvo->consultas_lim : 0,
                     expandiu ? " por paciente de outro municipio)" : "");
            return;
        }

        snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Tipo invalido (use VACINA ou CONSULTA)\n", estado_id);
        return;
    }

    snprintf(resp, tam_resp, "ERRO|ESTADO=%d|MSG=Comando desconhecido (%s)\n", estado_id, cmd);
}

int main(int argc, char *argv[]) {
    int estado_id = (argc > 1) ? atoi(argv[1]) : 1;
    int porta = (argc > 2) ? atoi(argv[2]) : 9000;

    Municipio municipios[NUM_MUN];
    inicializar_municipios(municipios);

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

    if (listen(srv, 16) < 0) {
        perror("listen");
        close(srv);
        return 1;
    }

    printf("[ESTADO %d] Aguardando conexoes da Federacao na porta %d (5 municipios: 1..5)...\n",
           estado_id, porta);
    fflush(stdout);

    while (1) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) {
            perror("accept");
            continue;
        }

        char buf[512];
        ssize_t n = recv(cli, buf, sizeof(buf) - 1, 0);
        if (n > 0) {
            buf[n] = '\0';
            char resp[1024];
            processar_comando(buf, resp, sizeof(resp), estado_id, municipios);
            printf("[ESTADO %d] Recebido: %s", estado_id, buf);
            if (buf[n - 1] != '\n') printf("\n");
            printf("[ESTADO %d] Enviado : %s", estado_id, resp);
            fflush(stdout);
            send(cli, resp, strlen(resp), 0);
        }
        close(cli);
    }

    close(srv);
    return 0;
}