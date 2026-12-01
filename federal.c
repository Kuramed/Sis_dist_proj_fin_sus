#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

int main(void) {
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
    addr.sin_port = htons(9000);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(srv);
        return 1;
    }

    listen(srv, 10);
    printf("[FEDERAL] Servidor na nuvem ouvindo sockets na porta 9000...\n");

    int ult_vacinas = -1;
    int ult_consultas = -1;

    while (1) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) continue;

        char buf[1024];
        ssize_t n = recv(cli, buf, sizeof(buf) - 1, 0);
        if (n > 0) {
            buf[n] = '\0';

            int est = 0, pessoas = 0, vac = 0, vac_lim = 0, cons = 0, cons_lim = 0, pend = 0;
            sscanf(buf, "ESTADO=%d;PESSOAS=%d;VACINAS_TOTAL=%d/%d;CONSULTAS_TOTAL=%d/%d;PENDENCIAS=%d",
                   &est, &pessoas, &vac, &vac_lim, &cons, &cons_lim, &pend);

            printf("\n[FEDERAL] Pacote recebido do Estado %d:\n", est);
            printf("          %s", buf);

            if (vac != ult_vacinas || cons != ult_consultas || pend > 0) {
                printf("[FEDERAL] >> BAIXA CONFIRMADA na base mensal! Estado %d | Pessoas: %d | Vacinas: %d/%d | Consultas: %d/%d | Pendencias: %d\n",
                       est, pessoas, vac, vac_lim, cons, cons_lim, pend);
                ult_vacinas = vac;
                ult_consultas = cons;
            } else {
                printf("[FEDERAL] >> Sincronizacao recebida (sem novas baixas desde a ultima leitura).\n");
            }

            const char *ack = "ACK_FEDERAL: BAIXA REGISTRADA\n";
            send(cli, ack, strlen(ack), 0);
            fflush(stdout);
        }
        close(cli);
    }

    close(srv);
    return 0;
}