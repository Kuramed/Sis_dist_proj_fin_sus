#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <sys/wait.h>
#include <arpa/inet.h>

#define MAX_REQS 256
#define NUM_MUN 10

typedef struct {
    char cmd[128];
    char descricao[160];
} ItemRequisicao;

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
        if (n == 0) break;
        buf[total++] = c;
        if (c == '\n') break;
    }
    buf[total] = '\0';
    return (ssize_t)total;
}

static void limpar_stdin(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF) {
    }
}

static void mostrar_municipios(void) {
    printf("\n--- MUNICIPIOS DO ESPIRITO SANTO (ES) ---\n");
    for (int i = 0; i < NUM_MUN; i++) {
        printf("  %2d - %s\n", i + 1, NOMES_ES[i]);
    }
    printf("-----------------------------------------\n");
}

static int adicionar_requisicao(ItemRequisicao *vetor, int *qtd, const char *cmd, const char *desc) {
    if (*qtd >= MAX_REQS) {
        printf("[AVISO] Vetor de requisicoes cheio (%d/%d).\n", *qtd, MAX_REQS);
        return 0;
    }
    snprintf(vetor[*qtd].cmd, sizeof(vetor[*qtd].cmd), "%s", cmd);
    snprintf(vetor[*qtd].descricao, sizeof(vetor[*qtd].descricao), "%s", desc);
    (*qtd)++;
    return 1;
}

static void executar_requisicao_unica(const char *ip, int porta, const ItemRequisicao *item, int indice) {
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
        printf("[FILHO PID %d | REQ #%02d] Erro ao conectar em %s:%d (%s)\n",
               getpid(), indice + 1, ip, porta, strerror(errno));
        close(sock);
        return;
    }

    char envio[256];
    snprintf(envio, sizeof(envio), "%s\n", item->cmd);
    if (enviar_tudo(sock, envio, strlen(envio)) < 0) {
        perror("send");
        close(sock);
        return;
    }

    char resp[2560];
    ssize_t n = receber_linha(sock, resp, sizeof(resp));
    char log_buf[3200];
    if (n > 0) {
        snprintf(log_buf, sizeof(log_buf),
                 "[FILHO PID %d | REQ #%02d] (%s)\n  -> ENVIO: %s\n  -> RESP : %s",
                 getpid(), indice + 1, item->descricao, item->cmd, resp);
    } else {
        snprintf(log_buf, sizeof(log_buf),
                 "[FILHO PID %d | REQ #%02d] Sem resposta do servidor.\n",
                 getpid(), indice + 1);
    }
    printf("%s", log_buf);
    fflush(stdout);

    close(sock);
}

static void disparar_vetor_com_fork(const char *ip, int porta, ItemRequisicao *vetor, int *qtd) {
    if (*qtd == 0) {
        printf("[AVISO] O vetor de requisicoes esta vazio. Adicione itens primeiro.\n");
        return;
    }

    printf("\n=== DISPARANDO %d REQUISICOES VIA fork() PARA %s:%d ===\n", *qtd, ip, porta);
    fflush(stdout);

    for (int i = 0; i < *qtd; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            continue;
        }
        if (pid == 0) {
            executar_requisicao_unica(ip, porta, &vetor[i], i);
            _exit(0);
        }
    }

    while (wait(NULL) > 0) {
    }

    printf("=== LOTE CONCLUIDO (%d PROCESSOS FILHOS FINALIZADOS) ===\n", *qtd);
    *qtd = 0;
}

int main(int argc, char *argv[]) {
    const char *ip = (argc > 1) ? argv[1] : "127.0.0.1";
    int porta = (argc > 2) ? atoi(argv[2]) : 9000;

    ItemRequisicao vetor[MAX_REQS];
    int qtd = 0;
    int opcao = 0;

    while (1) {
        printf("\n--- MENU FEDERACAO - ESPIRITO SANTO (%s:%d) ---\n", ip, porta);
        printf("Requisicoes no vetor: %d/%d\n", qtd, MAX_REQS);
        printf("1. Adicionar atendimento manual ao vetor (destino, servico, origem, CPF)\n");
        printf("2. Adicionar esgotamento de servico ao vetor (ESGOTAR)\n");
        printf("3. Gerar lote distribuido nos 10 municipios do ES\n");
        printf("4. Gerar teste de balanceamento (incremento Y, decremento X, esgotado)\n");
        printf("5. Listar vetor de requisicoes atual\n");
        printf("6. Disparar vetor de requisicoes usando fork()\n");
        printf("7. Consultar STATUS dos 10 municipios do ES\n");
        printf("8. Aplicar VIRADA_MES (descontar debitos intermunicipais em X)\n");
        printf("9. Resetar Estado (RESET) e limpar vetor\n");
        printf("10. Ver tabela de municipios (1..10)\n");
        printf("11. Sair\n");
        printf("Escolha uma opcao: ");

        if (scanf("%d", &opcao) != 1) {
            limpar_stdin();
            printf("[ERRO] Entrada invalida.\n");
            continue;
        }
        limpar_stdin();

        if (opcao == 1) {
            int dest, orig, tipo_op;
            unsigned int cpf;
            mostrar_municipios();
            printf("Municipio de DESTINO Y (1..10): ");
            if (scanf("%d", &dest) != 1) { limpar_stdin(); continue; }
            printf("Servico (1 = VACINA, 2 = CONSULTA): ");
            if (scanf("%d", &tipo_op) != 1) { limpar_stdin(); continue; }
            printf("Municipio de ORIGEM X do paciente (1..10): ");
            if (scanf("%d", &orig) != 1) { limpar_stdin(); continue; }
            printf("CPF do paciente (numerico, ate 32 bits, ex: 123456789): ");
            if (scanf("%u", &cpf) != 1) { limpar_stdin(); continue; }
            limpar_stdin();

            if (dest < 1 || dest > NUM_MUN || orig < 1 || orig > NUM_MUN || (tipo_op != 1 && tipo_op != 2)) {
                printf("[ERRO] Valores invalidos.\n");
                continue;
            }

            const char *servico = (tipo_op == 1) ? "VACINA" : "CONSULTA";
            char cmd[128], desc[160];
            snprintf(cmd, sizeof(cmd), "ATENDER|%d|%s|%d|%u", dest, servico, orig, cpf);
            snprintf(desc, sizeof(desc), "%s em %s (%d) | Origem %s (%d) | CPF %u",
                     servico, NOMES_ES[dest - 1], dest, NOMES_ES[orig - 1], orig, cpf);
            if (adicionar_requisicao(vetor, &qtd, cmd, desc)) {
                printf("[OK] Adicionado: %s\n", desc);
            }
        } else if (opcao == 2) {
            int mun, tipo_op;
            mostrar_municipios();
            printf("Municipio para ESGOTAR (1..10): ");
            if (scanf("%d", &mun) != 1) { limpar_stdin(); continue; }
            printf("Servico (1 = VACINA, 2 = CONSULTA): ");
            if (scanf("%d", &tipo_op) != 1) { limpar_stdin(); continue; }
            limpar_stdin();

            if (mun < 1 || mun > NUM_MUN || (tipo_op != 1 && tipo_op != 2)) {
                printf("[ERRO] Valores invalidos.\n");
                continue;
            }

            const char *servico = (tipo_op == 1) ? "VACINA" : "CONSULTA";
            char cmd[128], desc[160];
            snprintf(cmd, sizeof(cmd), "ESGOTAR|%d|%s", mun, servico);
            snprintf(desc, sizeof(desc), "Esgotar %s em %s (%d)", servico, NOMES_ES[mun - 1], mun);
            if (adicionar_requisicao(vetor, &qtd, cmd, desc)) {
                printf("[OK] Adicionado: %s\n", desc);
            }
        } else if (opcao == 3) {
            for (int i = 1; i <= NUM_MUN; i++) {
                char cmd[128], desc[160];
                const char *serv = (i % 2 == 1) ? "VACINA" : "CONSULTA";
                int orig = (i == NUM_MUN) ? 1 : (i + 1);
                unsigned int cpf = 100000000U + (unsigned int)i;
                snprintf(cmd, sizeof(cmd), "ATENDER|%d|%s|%d|%u", i, serv, orig, cpf);
                snprintf(desc, sizeof(desc), "Lote %s em %s (%d) | Origem %s (%d)",
                         serv, NOMES_ES[i - 1], i, NOMES_ES[orig - 1], orig);
                adicionar_requisicao(vetor, &qtd, cmd, desc);
            }
            printf("[OK] 10 requisicoes adicionadas ao vetor.\n");
        } else if (opcao == 4) {
            adicionar_requisicao(vetor, &qtd, "ESGOTAR|4|VACINA", "Esgotar VACINA em Cariacica (4)");
            adicionar_requisicao(vetor, &qtd, "ATENDER|4|VACINA|5|222333444", "Paciente de Guarapari (5) em Cariacica (4) #1");
            adicionar_requisicao(vetor, &qtd, "ATENDER|4|VACINA|5|222333445", "Paciente de Guarapari (5) em Cariacica (4) #2");
            adicionar_requisicao(vetor, &qtd, "ATENDER|4|VACINA|5|222333446", "Paciente de Guarapari (5) em Cariacica (4) #3");
            adicionar_requisicao(vetor, &qtd, "ATENDER|4|VACINA|4|555666777", "Paciente local de Cariacica (4) com servico esgotado");
            printf("[OK] Cenario de balanceamento (incremento Y / decremento X / esgotado) adicionado ao vetor.\n");
        } else if (opcao == 5) {
            if (qtd == 0) {
                printf("[INFO] Vetor vazio.\n");
            } else {
                printf("\n--- VETOR DE REQUISICOES (%d itens) ---\n", qtd);
                for (int i = 0; i < qtd; i++) {
                    printf("  #%02d | %-26s | %s\n", i + 1, vetor[i].cmd, vetor[i].descricao);
                }
            }
        } else if (opcao == 6) {
            disparar_vetor_com_fork(ip, porta, vetor, &qtd);
        } else if (opcao == 7) {
            ItemRequisicao st = { "STATUS", "Consulta de status dos 10 municipios do ES" };
            executar_requisicao_unica(ip, porta, &st, 0);
        } else if (opcao == 8) {
            ItemRequisicao vm = { "VIRADA_MES", "Aplicar virada de mes e descontar debitos em X" };
            executar_requisicao_unica(ip, porta, &vm, 0);
        } else if (opcao == 9) {
            qtd = 0;
            ItemRequisicao rst = { "RESET", "Reiniciar cotas (50) e contadores do ES" };
            executar_requisicao_unica(ip, porta, &rst, 0);
        } else if (opcao == 10) {
            mostrar_municipios();
        } else if (opcao == 11) {
            printf("Encerrando cliente da Federacao.\n");
            break;
        } else {
            printf("[ERRO] Opcao invalida.\n");
        }
    }

    return 0;
}