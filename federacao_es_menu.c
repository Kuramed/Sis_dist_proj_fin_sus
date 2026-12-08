#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <arpa/inet.h>

#define MAX_REQS 256
#define NUM_MUN 10

typedef struct {
    char comando[128];
    char descricao[180];
} Requisicao;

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
        if (n == 0) {
            break;
        }
        buf[total++] = c;
        if (c == '\n') {
            break;
        }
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
    if (n > 0) {
        size_t len = strlen(resp);
        while (len > 0 && (resp[len - 1] == '\n' || resp[len - 1] == '\r')) {
            resp[--len] = '\0';
        }
        printf("[FILHO PID %d | REQ #%02d] (%s)\n  -> ENVIO: %s\n  -> RESP : %s\n",
               getpid(), idx + 1, req->descricao, req->comando, resp);
    } else {
        printf("[FILHO PID %d | REQ #%02d] Sem resposta do Estado\n", getpid(), idx + 1);
    }
    fflush(stdout);
    close(sock);
}

static void adicionar_req(Requisicao vetor[], int *qtd, const char *cmd, const char *desc) {
    if (*qtd >= MAX_REQS) {
        printf("Vetor cheio (maximo %d requisicoes).\n", MAX_REQS);
        return;
    }
    snprintf(vetor[*qtd].comando, sizeof(vetor[*qtd].comando), "%s", cmd);
    snprintf(vetor[*qtd].descricao, sizeof(vetor[*qtd].descricao), "%s", desc);
    (*qtd)++;
}

static void disparar_vetor_com_fork(const char *ip, int porta, Requisicao vetor[], int *qtd) {
    if (*qtd == 0) {
        printf("O vetor de requisicoes esta vazio.\n");
        return;
    }

    printf("\n=== Disparando %d requisicoes do vetor via fork() para %s:%d ===\n", *qtd, ip, porta);
    fflush(stdout);

    for (int i = 0; i < *qtd; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            continue;
        }
        if (pid == 0) {
            enviar_unica_requisicao(ip, porta, i, &vetor[i]);
            _exit(0);
        }
    }

    while (wait(NULL) > 0) {
    }

    printf("=== Todas as %d requisicoes foram processadas pelos filhos ===\n\n", *qtd);
    *qtd = 0;
}

static int ler_inteiro(const char *prompt) {
    char buf[64];
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, sizeof(buf), stdin)) return -1;
    return atoi(buf);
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

    Requisicao vetor[MAX_REQS];
    int qtd = 0;

    while (1) {
        printf("\n--- MENU FEDERACAO - ESPIRITO SANTO (%s:%d) ---\n", ip, porta);
        printf("Requisicoes no vetor: %d/%d\n", qtd, MAX_REQS);
        printf("1. Adicionar atendimento manual ao vetor (destino, servico, origem)\n");
        printf("2. Adicionar esgotamento de servico ao vetor (ESGOTAR)\n");
        printf("3. Gerar lote distribuido nos 10 municipios do ES\n");
        printf("4. Gerar teste de esgotamento (grafo + proximo) e incremento dinamico\n");
        printf("5. Listar vetor de requisicoes atual\n");
        printf("6. Disparar vetor de requisicoes usando fork()\n");
        printf("7. Consultar STATUS dos 10 municipios do ES\n");
        printf("8. Resetar Estado (RESET) e limpar vetor\n");
        printf("9. Ver tabela de municipios (1..10)\n");
        printf("0. Sair\n");

        int op = ler_inteiro("Escolha uma opcao: ");
        if (op == 0) break;

        if (op == 1) {
            listar_municipios_es();
            int dest = ler_inteiro("Municipio de destino (1 a 10): ");
            int srv_op = ler_inteiro("Servico (1 = VACINA, 2 = CONSULTA): ");
            int orig = ler_inteiro("Municipio de origem do paciente (1 a 10): ");

            if (dest < 1 || dest > NUM_MUN || orig < 1 || orig > NUM_MUN || (srv_op != 1 && srv_op != 2)) {
                printf("Valores invalidos.\n");
                continue;
            }
            const char *tipo = (srv_op == 1) ? "VACINA" : "CONSULTA";
            char cmd[128], desc[180];
            snprintf(cmd, sizeof(cmd), "ATENDER|%d|%s|%d", dest, tipo, orig);
            snprintf(desc, sizeof(desc), "%s em %s (%d) <- Origem %s (%d)",
                     tipo, NOMES_ES[dest - 1], dest, NOMES_ES[orig - 1], orig);
            adicionar_req(vetor, &qtd, cmd, desc);
            printf("Adicionado ao vetor: %s\n", cmd);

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
            adicionar_req(vetor, &qtd, cmd, desc);
            printf("Adicionado ao vetor: %s\n", cmd);

        } else if (op == 3) {
            int total = ler_inteiro("Quantas requisicoes gerar distribuidas entre os 10 municipios? ");
            if (total <= 0) continue;
            for (int i = 0; i < total && qtd < MAX_REQS; i++) {
                int dest = (i % NUM_MUN) + 1;
                int orig = (i % 2 == 0) ? dest : (((dest + 1) % NUM_MUN) + 1);
                const char *tipo = ((i / NUM_MUN) % 2 == 0) ? "VACINA" : "CONSULTA";
                char cmd[128], desc[180];
                snprintf(cmd, sizeof(cmd), "ATENDER|%d|%s|%d", dest, tipo, orig);
                snprintf(desc, sizeof(desc), "%s em %s (%d) <- Origem %s (%d)",
                         tipo, NOMES_ES[dest - 1], dest, NOMES_ES[orig - 1], orig);
                adicionar_req(vetor, &qtd, cmd, desc);
            }
            printf("Lote adicionado! Total no vetor: %d\n", qtd);

        } else if (op == 4) {
            listar_municipios_es();
            int dest = ler_inteiro("Municipio alvo (1 a 10): ");
            int srv_op = ler_inteiro("Servico (1 = VACINA, 2 = CONSULTA): ");
            int extras = ler_inteiro("Quantos pacientes de OUTRO municipio apos esgotar? ");
            if (dest < 1 || dest > NUM_MUN || (srv_op != 1 && srv_op != 2) || extras < 0) {
                printf("Valores invalidos.\n");
                continue;
            }
            const char *tipo = (srv_op == 1) ? "VACINA" : "CONSULTA";
            int outro_mun = (dest % NUM_MUN) + 1;
            char cmd[128], desc[180];

            snprintf(cmd, sizeof(cmd), "ESGOTAR|%d|%s", dest, tipo);
            snprintf(desc, sizeof(desc), "Esgotar %s em %s (%d)", tipo, NOMES_ES[dest - 1], dest);
            adicionar_req(vetor, &qtd, cmd, desc);

            snprintf(cmd, sizeof(cmd), "ATENDER|%d|%s|%d", dest, tipo, dest);
            snprintf(desc, sizeof(desc), "Tentativa local esgotada em %s (%d) -> consulta grafo",
                     NOMES_ES[dest - 1], dest);
            adicionar_req(vetor, &qtd, cmd, desc);

            for (int k = 0; k < extras; k++) {
                snprintf(cmd, sizeof(cmd), "ATENDER|%d|%s|%d", dest, tipo, outro_mun);
                snprintf(desc, sizeof(desc), "Intermunicipal #%d em %s (%d) <- %s (%d)",
                         k + 1, NOMES_ES[dest - 1], dest, NOMES_ES[outro_mun - 1], outro_mun);
                adicionar_req(vetor, &qtd, cmd, desc);
            }
            printf("Cenario montado no vetor (%d requisicoes no total).\n", qtd);

        } else if (op == 5) {
            if (qtd == 0) {
                printf("Vetor vazio.\n");
            } else {
                printf("\n--- Vetor de Requisicoes (%d itens) ---\n", qtd);
                for (int i = 0; i < qtd; i++) {
                    printf("  [%02d] %-26s | %s\n", i + 1, vetor[i].comando, vetor[i].descricao);
                }
            }

        } else if (op == 6) {
            disparar_vetor_com_fork(ip, porta, vetor, &qtd);

        } else if (op == 7) {
            Requisicao r = {"STATUS", "Consulta de status dos 10 municipios do ES"};
            enviar_unica_requisicao(ip, porta, 0, &r);

        } else if (op == 8) {
            qtd = 0;
            Requisicao r = {"RESET", "Reset do Estado ES (10 municipios e grafo)"};
            enviar_unica_requisicao(ip, porta, 0, &r);

        } else if (op == 9) {
            listar_municipios_es();

        } else {
            printf("Opcao invalida.\n");
        }
    }

    return 0;
}