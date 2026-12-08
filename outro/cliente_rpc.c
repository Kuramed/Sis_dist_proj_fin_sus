#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sus_rpc.h"
#include "sus_comum.h"

static unsigned int derivar_municipio_do_cpf(unsigned int cpf) {
    return (cpf % NUM_MUNICIPIOS) + 1U;
}

static unsigned int derivar_estado_do_cpf(unsigned int cpf) {
    return ((cpf / 100U) % 31U) + 1U;
}

int main(int argc, char *argv[]) {
    const char *host_estado = (argc > 1) ? argv[1] : "127.0.0.1";

    CLIENT *clnt = clnt_create(host_estado, SUS_ESTADO_PROG, SUS_ESTADO_VERS, "tcp");
    if (clnt == NULL) {
        clnt_pcreateerror(host_estado);
        return 1;
    }

    int opcao = 1;
    while (opcao != 0) {
        printf("\n1 - Novo atendimento (Vacina / Consulta)\n");
        printf("2 - Ver relatorio completo dos 10 municipios\n");
        printf("0 - Sair\n");
        printf("Escolha: ");
        if (scanf("%d", &opcao) != 1) {
            break;
        }
        getchar(); 

        if (opcao == 2) {
            int est = 9;
            char **rel = relatorio_municipios_1(&est, clnt);
            if (rel && *rel) {
                printf("%s\n", *rel);
            } else {
                clnt_perror(clnt, "Falha ao obter relatorio RPC");
            }
            continue;
        }

        if (opcao != 1) {
            break;
        }

        char nome[64];
        char cpf_str[32];
        int tipo_evento = 1;
        char servico[64];

        printf("Nome do usuario: ");
        if (!fgets(nome, sizeof(nome), stdin)) {
            break;
        }
        nome[strcspn(nome, "\n")] = '\0';

        printf("CPF (9 digitos): ");
        if (!fgets(cpf_str, sizeof(cpf_str), stdin)) {
            break;
        }
        cpf_str[strcspn(cpf_str, "\n")] = '\0';

        if (strlen(cpf_str) != 9) {
            printf("[AVISO] Informe um CPF com exatamente 9 digitos (ex: 123456789).\n");
            continue;
        }

        unsigned long long cpf_lido = strtoull(cpf_str, NULL, 10);
        unsigned int cpf32 = (unsigned int)(cpf_lido & 0xFFFFFFFFULL);
        unsigned int estado = derivar_estado_do_cpf(cpf32);
        unsigned int mun = derivar_municipio_do_cpf(cpf32);

        printf("Tipo de atendimento (1 = vacina, 2 = consulta): ");
        if (scanf("%d", &tipo_evento) != 1) {
            break;
        }
        getchar();

        if (tipo_evento == 1) {
            printf("Qual vacina? ");
        } else {
            printf("Qual consulta? ");
        }

        if (!fgets(servico, sizeof(servico), stdin)) {
            break;
        }
        servico[strcspn(servico, "\n")] = '\0';

        Requisicao r_local;
        memset(&r_local, 0, sizeof(r_local));
        r_local.cpf = cpf32;
        r_local.flag_op = OP_ESCRITA;
        r_local.estado = estado;
        r_local.municipio = mun;
        r_local.tipo_evento = tipo_evento;
        snprintf(r_local.servico, TAM_TEXTO, "%s", servico);
        r_local.crc32 = crc32_requisicao(r_local);

        ReqRPC req_rpc;
        memset(&req_rpc, 0, sizeof(req_rpc));
        req_rpc.cpf = r_local.cpf;
        req_rpc.flag_op = r_local.flag_op;
        req_rpc.estado_origem = r_local.estado;
        req_rpc.mun_origem = r_local.municipio;
        req_rpc.tipo_evento = r_local.tipo_evento;
        req_rpc.servico = r_local.servico;
        req_rpc.nome_usuario = nome;
        req_rpc.crc32 = r_local.crc32;

        RespRPC *resp = processar_req_1(&req_rpc, clnt);
        if (resp == NULL) {
            clnt_perror(clnt, "Falha na chamada RPC PROCESSAR_REQ");
            break;
        }

        uint64_t id43 = 0;
        uint32_t est5 = 0, mun16 = 0;
        separar_id64((uint64_t)resp->id64, &id43, &est5, &mun16);

        printf("\nResposta -> status: %d | mun_atendimento: %u | %s\n",
               resp->status, resp->mun_atendimento, resp->mensagem);
        printf("Retorno 64 bits: %llu (0x%016llX)\n",
               (unsigned long long)resp->id64, (unsigned long long)resp->id64);
        printf("Decodificado -> ID/Hash (43b): %llu | Estado (5b): %u | Mun (16b): %u\n",
               (unsigned long long)id43, est5, mun16);
    }

    clnt_destroy(clnt);
    return 0;
}