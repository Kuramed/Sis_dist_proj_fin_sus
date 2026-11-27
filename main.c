#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define LIMITE_SERVICO 50
#define TAM_TEXTO 64

typedef struct {
    uint32_t cpf;                  
    uint64_t id64;                
    int      tipo;                 
    char     servico[TAM_TEXTO];   
    int      estado_origem;
    int      municipio_origem;
    int      estado_destino;
    int      municipio_destino;
    uint32_t checksum;             
} Requisicao;

uint64_t montar_id64(uint64_t id, uint32_t estado, uint32_t municipio) {
    uint64_t parte_id = id & ((1ULL << 43) - 1ULL);
    uint64_t parte_estado = (uint64_t)(estado & 0x1F);     
    uint64_t parte_mun = (uint64_t)(municipio & 0xFFFF);  

    uint64_t resultado = 0;
    resultado = resultado | (parte_id << 21);
    resultado = resultado | (parte_estado << 16);
    resultado = resultado | parte_mun;

    return resultado;
}

void separar_id64(uint64_t id64, uint64_t *id, uint32_t *estado, uint32_t *municipio) {
    *municipio = (uint32_t)(id64 & 0xFFFFULL);
    *estado    = (uint32_t)((id64 >> 16) & 0x1FULL);
    *id        = (id64 >> 21) & ((1ULL << 43) - 1ULL);
}

uint32_t calcular_checksum_bytes(const void *dados, size_t tamanho) {
    const unsigned char *bytes = (const unsigned char *)dados;
    uint32_t soma = 0;

    for (size_t i = 0; i < tamanho; i++) {
        soma += bytes[i];
    }

    return soma;
}

uint32_t checksum_requisicao(Requisicao req) {
    req.checksum = 0;
    return calcular_checksum_bytes(&req, sizeof(Requisicao));
}

int main(void) {
    uint64_t matricula_in = 123456789ULL;
    uint32_t estado_in = 7;         
    uint32_t mun_in = 1024;         

    uint64_t id_montado = montar_id64(matricula_in, estado_in, mun_in);

    uint64_t matricula_out = 0;
    uint32_t estado_out = 0;
    uint32_t mun_out = 0;
    separar_id64(id_montado, &matricula_out, &estado_out, &mun_out);

    printf("ID 64 bits montado: %llu\n", (unsigned long long)id_montado);
    printf("Separado -> ID: %llu | Estado: %u | Municipio: %u\n\n",
           (unsigned long long)matricula_out, estado_out, mun_out);

    Requisicao req;
    memset(&req, 0, sizeof(req));
    req.cpf = 1234567890U;
    req.id64 = id_montado;
    req.tipo = 1; /* 1 = vacina */
    snprintf(req.servico, TAM_TEXTO, "febre amarela");
    req.estado_origem = estado_in;
    req.municipio_origem = mun_in;
    req.estado_destino = estado_in;
    req.municipio_destino = mun_in;

    req.checksum = checksum_requisicao(req);
    printf("Checksum original: %u\n", req.checksum);

    if (checksum_requisicao(req) == req.checksum) {
        printf("Integridade OK (sem alteracao).\n");
    } else {
        printf("ERRO de integridade!\n");
    }

    snprintf(req.servico, TAM_TEXTO, "raiva");
    if (checksum_requisicao(req) == req.checksum) {
        printf("Integridade OK.\n");
    } else {
        printf("ALERTA: dado estranho! Checksum esperado %u, atual %u.\n",
               req.checksum, checksum_requisicao(req));
    }

    return 0;
}