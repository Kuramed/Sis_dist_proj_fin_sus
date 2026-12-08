#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <arpa/inet.h>

static void trim_newline(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[--n] = '\0';
    }
}

static void trim_spaces(char *s) {
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    size_t i = 0;
    while (s[i] && isspace((unsigned char)s[i])) {
        i++;
    }
    if (i > 0) {
        memmove(s, s + i, strlen(s + i) + 1);
    }
}

static void enviar_comando(const char *ip, int porta, const char *cmd) {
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

    char envio[512];
    snprintf(envio, sizeof(envio), "%s\n", cmd);
    send(sock, envio, strlen(envio), 0);

    char resp[1024];
    ssize_t n = recv(sock, resp, sizeof(resp) - 1, 0);
    if (n > 0) {
        resp[n] = '\0';
        trim_newline(resp);
        printf("RESP: %s\n", resp);
    } else {
        printf("RESP: (sem resposta ou conexao encerrada)\n");
    }

    close(sock);
}

static void rodar_roteiro_auto(const char *ip, int porta) {
    printf("=== Rodando roteiro automatico em %s:%d ===\n\n", ip, porta);

    enviar_comando(ip, porta, "RESET");
    enviar_comando(ip, porta, "ATENDER|1|VACINA|1");
    enviar_comando(ip, porta, "ATENDER|2|CONSULTA|4");

    /* Leva municipio 3 a 50/50 de vacinas e testa incrementos dinamicos (51, 52...) */
    for (int i = 0; i < 50; i++) {
        enviar_comando(ip, porta, "ATENDER|3|VACINA|3");
    }
    enviar_comando(ip, porta, "ATENDER|3|VACINA|1");
    enviar_comando(ip, porta, "ATENDER|3|VACINA|2");

    /* Paciente do proprio municipio 3 apos esgotar -> resposta direta */
    enviar_comando(ip, porta, "ATENDER|3|VACINA|3");

    /* Forca esgotamento de CONSULTA no municipio 1 e testa resposta direta */
    enviar_comando(ip, porta, "ESGOTAR|1|CONSULTA");
    enviar_comando(ip, porta, "ATENDER|1|CONSULTA|1");

    enviar_comando(ip, porta, "STATUS");
}

static void imprimir_ajuda(void) {
    printf("\nComandos disponiveis (digite e aperte ENTER):\n");
    printf("  STATUS                           -> consulta cotas/limites dos 5 municipios\n");
    printf("  ATENDER|<1..5>|<VACINA|CONSULTA>|<mun_origem>\n");
    printf("  ESGOTAR|<1..5>|<VACINA|CONSULTA> -> esgota o servico no municipio\n");
    printf("  RESET                            -> reinicia os 5 municipios para 0/50\n");
    printf("  AUTO                             -> executa o roteiro automatico de teste\n");
    printf("  AJUDA                            -> mostra esta lista\n");
    printf("  SAIR                             -> encerra o simulador\n\n");
}

int main(int argc, char *argv[]) {
    const char *ip = (argc > 1) ? argv[1] : "127.0.0.1";
    int porta = (argc > 2) ? atoi(argv[2]) : 9000;
    int modo_auto = (argc > 3 && strcmp(argv[3], "auto") == 0) ? 1 : 0;

    if (modo_auto) {
        rodar_roteiro_auto(ip, porta);
        return 0;
    }

    printf("=== Simulador Interativo da Federacao (%s:%d) ===\n", ip, porta);
    imprimir_ajuda();

    char linha[512];
    while (1) {
        printf("federacao> ");
        fflush(stdout);

        if (!fgets(linha, sizeof(linha), stdin)) {
            printf("\n");
            break;
        }

        trim_newline(linha);
        trim_spaces(linha);

        if (linha[0] == '\0') {
            continue;
        }

        if (strcasecmp(linha, "SAIR") == 0 || strcasecmp(linha, "EXIT") == 0) {
            break;
        }
        if (strcasecmp(linha, "AJUDA") == 0 || strcasecmp(linha, "HELP") == 0) {
            imprimir_ajuda();
            continue;
        }
        if (strcasecmp(linha, "AUTO") == 0) {
            rodar_roteiro_auto(ip, porta);
            continue;
        }

        enviar_comando(ip, porta, linha);
    }

    return 0;
}