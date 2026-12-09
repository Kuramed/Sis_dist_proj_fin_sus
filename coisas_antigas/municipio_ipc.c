#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "sus_comum.h"

int main(int argc, char *argv[]) {
    int id_mun = (argc > 1) ? atoi(argv[1]) : 1;
    if (id_mun < 1 || id_mun > NUM_MUNICIPIOS) {
        printf("Uso: %s <id_municipio de 1 a 10>\n", argv[0]);
        return 1;
    }

    MemoriaMunicipio *mem = abrir_shm_municipio(id_mun, 0);
    if (!mem) {
        printf("Falha ao abrir SHM do Municipio%d. Certifique-se de que ./estado esta rodando.\n", id_mun);
        return 1;
    }

    sem_wait(&mem->semaforo);
    printf("[%s | ID %d] Pessoas atendidas: %d | Vacinas gastas: %d/%d | Consultas gastas: %d/%d | Pendentes: %d\n",
           mem->nome, mem->id_municipio,
           mem->pessoas_atendidas,
           mem->vacinas_gastas, LIMITE_SERVICO,
           mem->consultas_gastas, LIMITE_SERVICO,
           mem->pendentes);
    sem_post(&mem->semaforo);

    fechar_shm_municipio(mem, id_mun, 0);
    return 0;
}