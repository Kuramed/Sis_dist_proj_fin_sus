#include <stdio.h>
#include <string.h>
#include "sus_comum.h"

uint64_t processar_requisicao(Requisicao req, const char *nome_usuario) {
    /* 1. Checa integridade com CRC32 */
    if (crc32_requisicao(req) != req.crc32) {
        printf("[ERRO] CRC32 invalido! Dados foram alterados.\n");
        return 0ULL;
    }

    uint8_t op = req.flag_op & 0x03U;
    if (op == OP_LEITURA) {
        printf("[INFO] Operacao de LEITURA recebida.\n");
    } else if (op == OP_ESCRITA) {
        printf("[INFO] Operacao de ESCRITA recebida (%s).\n", req.servico);
    } else {
        printf("[ERRO] Flag de 2 bits invalida: %u\n", op);
        return 0ULL;
    }

    uint64_t id_user = hash_usuario_43bits(req.cpf, nome_usuario);
    return montar_id64(id_user, req.estado, req.municipio);
}

int main(void) {
    Requisicao req;
    memset(&req, 0, sizeof(req));

    req.cpf = 987654321U;
    req.flag_op = OP_ESCRITA;     
    req.estado = 9;               
    req.municipio = 52087;        
    req.tipo_evento = 1;          
    snprintf(req.servico, sizeof(req.servico), "febre amarela");

    req.crc32 = crc32_requisicao(req);

    uint64_t resposta64 = processar_requisicao(req, "Joao Silva");

    if (resposta64 != 0ULL) {
        uint64_t id_out = 0;
        uint32_t est_out = 0, mun_out = 0;
        separar_id64(resposta64, &id_out, &est_out, &mun_out);

        printf("Retorno 64 bits: %llu (0x%016llX)\n",
               (unsigned long long)resposta64, (unsigned long long)resposta64);
        printf("Decodificado -> Hash User (43b): %llu | Estado (5b): %u | Mun (16b): %u\n",
               (unsigned long long)id_out, est_out, mun_out);
    }

    return 0;
}