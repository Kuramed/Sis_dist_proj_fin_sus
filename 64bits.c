#include <stdio.h>
#include <stdint.h>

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