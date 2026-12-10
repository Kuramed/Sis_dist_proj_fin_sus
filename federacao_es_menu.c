#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <arpa/inet.h>

#define CAP_INICIAL 16
#define NUM_MUN 10

typedef struct {
    char comando[128];
    char descricao[180];
} Requisicao;

typedef struct {
    Requisicao *itens;
    int qtd;
    int cap;
} FilaRequisicoes;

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

static int origem_pelo_penultimo_digito(uint32_t cpf) {
    return (int)(((cpf / 10U) % 10U) + 1U);
}

static int fila_init(FilaRequisicoes *fila, int cap_inicial) {
    fila->itens = malloc((size_t)cap_inicial * sizeof(Requisicao));
    if (!fila->itens) {
        perror("malloc");
        fila->qtd = 0;
        fila->cap = 0;
        return -1;
    }
    fila->qtd = 0;
    fila->cap = cap_inicial;
    return 0;
}

static void fila_liberar(FilaRequisicoes *fila) {
    free(fila->itens);
    fila->itens = NULL;
    fila->qtd = 0;
    fila->cap = 0;
}

static int fila_adicionar(FilaRequisicoes *fila, const char *cmd, const char *desc) {
    if (fila->qtd >= fila->cap) {
        int nova_cap = (fila->cap > 0) ? (fila->cap * 2) : CAP_INICIAL;
        Requisicao *tmp = realloc(fila->itens, (size_t)nova_cap * sizeof(Requisicao));
        if (!tmp) {
            perror("realloc");
            return -1;
        }
        fila->itens = tmp;
        fila->cap = nova_cap;
    }

    snprintf(fila->itens[fila->qtd].comando, sizeof(fila->itens[fila->qtd].comando), "%s", cmd);
    snprintf(fila->itens[fila->qtd].descricao, sizeof(fila->itens[fila->qtd].descricao), "%s", desc);
    fila->qtd++;
    return 0;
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

static void enviar_unica_requisicao(const char *ip, int porta, int idx, const Requisicao *req) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket");
        return;
    }

    struct sockaddr_in srv;
    memset(&srv, 0, sizeof(srv));
    srv.sin_family = AF_INET;
    srv.sin_port = htons((uint16_t)porta);
    if (inet_pton(AF_INET, ip, &srv.sin_addr) <= 0) {
        perror("inet_pton");
        close(sock);
        return;
    }

    if (connect(sock, (struct sockaddr *)&srv, sizeof(srv)) < 0) {
        perror("connect");
        close(sock);
        return;
    }

    char envio[256];
    snprintf(envio, sizeof(envio), "%s\n", req->comando);
    if (enviar_tudo(sock, envio, strlen(envio)) < 0) {
        perror("send");
        close(sock);
        return;
    }

    char resp[2048];
    ssize_t n = receber_linha(sock, resp, sizeof(resp));
    char log_buf[3072];
    if (n > 0) {
        size_t len = strlen(resp);
        while (len > 0 && (resp[len - 1] == '\n' || resp[len - 1] == '\r')) {
            resp[--len] = '\0';
        }
        snprintf(log_buf, sizeof(log_buf),
                 "[FILHO PID %d | REQ #%02d] (%s)\n  -> ENVIO: %s\n  -> RESP : %s\n",
                 getpid(), idx + 1, req->descricao, req->comando, resp);
    } else {
        snprintf(log_buf, sizeof(log_buf),
                 "[FILHO PID %d | REQ #%02d] Sem resposta do Estado\n",
                 getpid(), idx + 1);
    }
    printf("%s", log_buf);
    fflush(stdout);
    close(sock);
}

static void disparar_fila_com_fork(const char *ip, int porta, FilaRequisicoes *fila) {
    if (fila->qtd == 0) {
        printf("O vetor de requisicoes esta vazio.\n");
        return;
    }

    int total_enviados = fila->qtd;
    printf("\n=== Disparando %d requisicoes via fork() para %s:%d ===\n", total_enviados, ip, porta);
    fflush(stdout);

    for (int i = 0; i < total_enviados; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            continue;
        }
        if (pid == 0) {
            enviar_unica_requisicao(ip, porta, i, &fila->itens[i]);
            _exit(0);
        }
    }

    while (wait(NULL) > 0) {
    }

    printf("=== Todas as %d requisicoes foram processadas pelos filhos ===\n\n", total_enviados);
    fila->qtd = 0;
}

static int ler_inteiro(const char *prompt) {
    char buf[64];
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, sizeof(buf), stdin)) return -1;
    return atoi(buf);
}

static unsigned long long ler_ull(const char *prompt) {
    char buf[64];
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, sizeof(buf), stdin)) return 0ULL;
    return strtoull(buf, NULL, 10);
}

static void listar_municipios_es(void) {
    printf("\nMunicipios do Espirito Santo (1..10):\n");
    for (int i = 0; i < NUM_MUN; i++) {
        printf("  %2d - %s\n", i + 1, NOMES_ES[i]);
    }
}

int main(int argc, char *argv[]) {
    const char *ip = (argc > 1) ? argv[1] : "127.0.0.1";
    int porta = (argc > 2) ? atoi(argv[2]) : 9000;

    FilaRequisicoes fila;
    if (fila_init(&fila, CAP_INICIAL) < 0) {
        return 1;
    }

    while (1) {
        printf("\n--- MENU FEDERACAO - ESPIRITO SANTO (%s:%d) ---\n", ip, porta);
        printf("Requisicoes na fila: %d (capacidade alocada: %d)\n", fila.qtd, fila.cap);
        printf("1. Adicionar atendimento manual ao vetor\n");
        printf("2. Adicionar esgotamento de servico ao vetor\n");
        printf("3. Gerar lote distribuido nos 10 municipios do ES\n");
        printf("4. Listar vetor de requisicoes atual\n");
        printf("5. Disparar vetor de requisicoes usando\n");
        printf("6. Consultar STATUS dos 10 municipios do ES\n");
        printf("7. Aplicar VIRADA_MES\n");
        printf("8. Resetar Estado e limpar vetor\n");
        printf("9. Ver tabela de municipios\n");
        printf("0. Sair\n");

        int op = ler_inteiro("Escolha uma opcao: ");
        if (op == 0) break;

        if (op == 1) {
            listar_municipios_es();
            int dest = ler_inteiro("Municipio de destino (1 a 10): ");
            int srv_op = ler_inteiro("Servico (1 = VACINA, 2 = CONSULTA): ");
            unsigned long long cpf_lido = ler_ull("CPF (numerico, ate 32 bits): ");
            uint32_t cpf32 = (uint32_t)(cpf_lido & 0xFFFFFFFFULL);

            if (dest < 1 || dest > NUM_MUN || (srv_op != 1 && srv_op != 2)) {
                printf("Valores invalidos.\n");
                continue;
            }
            int orig = origem_pelo_penultimo_digito(cpf32);
            const char *tipo = (srv_op == 1) ? "VACINA" : "CONSULTA";
            char cmd[128], desc[180];
            snprintf(cmd, sizeof(cmd), "ATENDER|%d|%s|%d|%u", dest, tipo, orig, cpf32);
            snprintf(desc, sizeof(desc), "%s em %s (%d) <- Origem %s (%d) via CPF %u",
                     tipo, NOMES_ES[dest - 1], dest, NOMES_ES[orig - 1], orig, cpf32);
            if (fila_adicionar(&fila, cmd, desc) == 0) {
                printf("Adicionado ao vetor: %s (Origem derivada pelo digito antes do ultimo: %d - %s)\n",
                       cmd, orig, NOMES_ES[orig - 1]);
            }

        } else if (op == 2) {
            listar_municipios_es();
            int dest = ler_inteiro("Municipio para esgotar (1 a 10): ");
            int srv_op = ler_inteiro("Servico (1 = VACINA, 2 = CONSULTA): ");
            if (dest < 1 || dest > NUM_MUN || (srv_op != 1 && srv_op != 2)) {
                printf("Valores invalidos.\n");
                continue;
            }
            const char *tipo = (srv_op == 1) ? "VACINA" : "CONSULTA";
            char cmd[128], desc[180];
            snprintf(cmd, sizeof(cmd), "ESGOTAR|%d|%s", dest, tipo);
            snprintf(desc, sizeof(desc), "Esgotar %s em %s (%d)", tipo, NOMES_ES[dest - 1], dest);
            if (fila_adicionar(&fila, cmd, desc) == 0) {
                printf("Adicionado ao vetor: %s\n", cmd);
            }

        } else if (op == 3) {
            int total = ler_inteiro("Quantas requisicoes gerar distribuidas entre os 10 municipios? ");
            if (total <= 0) continue;
            int adicionadas = 0;
            for (int i = 0; i < total; i++) {
                int dest = (i % NUM_MUN) + 1;
                const char *tipo = ((i / NUM_MUN) % 2 == 0) ? "VACINA" : "CONSULTA";
                uint32_t cpf = 100000000U + (uint32_t)(i * 10);
                int orig = origem_pelo_penultimo_digito(cpf);
                char cmd[128], desc[180];
                snprintf(cmd, sizeof(cmd), "ATENDER|%d|%s|%d|%u", dest, tipo, orig, cpf);
                snprintf(desc, sizeof(desc), "%s em %s (%d) <- Origem %s (%d) | CPF %u",
                         tipo, NOMES_ES[dest - 1], dest, NOMES_ES[orig - 1], orig, cpf);
                if (fila_adicionar(&fila, cmd, desc) != 0) break;
                adicionadas++;
            }
            printf("Lote adicionado (%d itens)! Total na fila: %d\n", adicionadas, fila.qtd);

        } else if (op == 4) {
            if (fila.qtd == 0) {
                printf("Vetor vazio.\n");
            } else {
                printf("\n--- Vetor de Requisicoes (%d itens) ---\n", fila.qtd);
                for (int i = 0; i < fila.qtd; i++) {
                    printf("  [%02d] %-34s | %s\n", i + 1, fila.itens[i].comando, fila.itens[i].descricao);
                }
            }

        } else if (op == 5) {
            disparar_fila_com_fork(ip, porta, &fila);

        } else if (op == 6) {
            Requisicao r = {"STATUS", "Consulta de status dos 10 municipios do ES"};
            enviar_unica_requisicao(ip, porta, 0, &r);

        } else if (op == 7) {
            Requisicao r = {"VIRADA_MES", "Aplicar virada de mes e descontar debitos intermunicipais"};
            enviar_unica_requisicao(ip, porta, 0, &r);

        } else if (op == 8) {
            fila.qtd = 0;
            Requisicao r = {"RESET", "Reset do Estado ES (10 municipios e grafo)"};
            enviar_unica_requisicao(ip, porta, 0, &r);

        } else if (op == 9) {
            listar_municipios_es();

        } else {
            printf("Opcao invalida.\n");
        }
    }

    fila_liberar(&fila);
    return 0;
}