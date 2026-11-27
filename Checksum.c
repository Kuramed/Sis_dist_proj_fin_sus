#include <stddef.h>
#include <stdint.h>

uint32_t calcular_checksum(const void *dados, size_t tamanho) {
    const unsigned char *bytes = (const unsigned char *)dados;
    uint32_t soma = 0;

    for (size_t i = 0; i < tamanho; i++) {
        soma += bytes[i];
    }

    return soma;
}

int verificar_checksum(const void *dados, size_t tamanho, uint32_t checksum_recebido) {
    uint32_t checksum_atual = calcular_checksum(dados, tamanho);
    if (checksum_atual == checksum_recebido) {
        return 1;
    }
    return 0;
} 