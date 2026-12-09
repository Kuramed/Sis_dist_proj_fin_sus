#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "sus_comum.h"

uint64_t montar_id64(uint64_t id43, uint32_t estado5, uint32_t mun16) {
    uint64_t p_id  = id43 & ((1ULL << 43) - 1ULL);
    uint64_t p_est = (uint64_t)(estado5 & 0x1FU);
    uint64_t p_mun = (uint64_t)(mun16 & 0xFFFFU);

    return (p_id << 21) | (p_est << 16) | p_mun;
}

void separar_id64(uint64_t id64, uint64_t *id43, uint32_t *estado5, uint32_t *mun16) {
    *mun16   = (uint32_t)(id64 & 0xFFFFULL);
    *estado5 = (uint32_t)((id64 >> 16) & 0x1FULL);
    *id43    = (id64 >> 21) & ((1ULL << 43) - 1ULL);
}

uint64_t hash_usuario_43bits(uint32_t cpf, const char *nome) {
    uint64_t hash = 5381ULL;
    hash = ((hash << 5) + hash) + cpf;

    for (size_t i = 0; nome[i] != '\0'; i++) {
        hash = ((hash << 5) + hash) + (unsigned char)nome[i];
    }

    return hash & ((1ULL << 43) - 1ULL);
}

uint32_t calcular_crc32(const void *dados, size_t tamanho) {
    const unsigned char *bytes = (const unsigned char *)dados;
    uint32_t crc = 0xFFFFFFFFU;

    for (size_t i = 0; i < tamanho; i++) {
        crc = crc ^ bytes[i];
        for (int bit = 0; bit < 8; bit++) {
            if (crc & 1U) {
                crc = (crc >> 1) ^ 0xEDB88320U;
            } else {
                crc = (crc >> 1);
            }
        }
    }
    return ~crc;
}

uint32_t crc32_requisicao(Requisicao req) {
    req.crc32 = 0;
    return calcular_crc32(&req, sizeof(Requisicao));
}

static void montar_nome_shm(char *buf, size_t tam, int id_mun) {
    snprintf(buf, tam, "/shm_sus_mun_%d", id_mun);
}

MemoriaMunicipio *abrir_shm_municipio(int id_mun, int criar) {
    char nome_shm[64];
    montar_nome_shm(nome_shm, sizeof(nome_shm), id_mun);

    int flags = criar ? (O_CREAT | O_RDWR) : O_RDWR;
    int fd = shm_open(nome_shm, flags, 0666);
    if (fd < 0) {
        perror("shm_open");
        return NULL;
    }

    if (criar) {
        if (ftruncate(fd, sizeof(MemoriaMunicipio)) < 0) {
            perror("ftruncate");
            close(fd);
            return NULL;
        }
    }

    MemoriaMunicipio *mem = mmap(NULL, sizeof(MemoriaMunicipio),
                                 PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);

    if (mem == MAP_FAILED) {
        perror("mmap");
        return NULL;
    }

    if (criar) {
        sem_init(&mem->semaforo, 1, 1);
        mem->id_municipio = id_mun;
        mem->id_estado = 9;
        snprintf(mem->nome, sizeof(mem->nome), "Municipio%d", id_mun);
        mem->tem_vacina = (id_mun % 2 == 0 || id_mun == 3 || id_mun == 5 || id_mun == 7);
        mem->tem_consulta = (id_mun != 3 && id_mun != 4 && id_mun != 8);
        mem->pessoas_atendidas = 0;
        mem->vacinas_gastas = 0;
        mem->consultas_gastas = 0;
        mem->desconto_prox_mes = 0;
        mem->pendentes = 0;
        mem->online = 1;
    }

    return mem;
}

int registrar_atendimento_shm(MemoriaMunicipio *mem, int tipo_evento, int eh_redirecionado) {
    if (!mem) return 0;
    int ok = 0;

    sem_wait(&mem->semaforo);

    if (tipo_evento == 1) { /* Aqui é Vacina */
        if (mem->tem_vacina && mem->vacinas_gastas < LIMITE_SERVICO) {
            mem->vacinas_gastas++;
            mem->pessoas_atendidas++;
            ok = 1;
        }
    } else if (tipo_evento == 2) { /* Aqui é Consulta */
        if (mem->tem_consulta && mem->consultas_gastas < LIMITE_SERVICO) {
            mem->consultas_gastas++;
            mem->pessoas_atendidas++;
            ok = 1;
        }
    }

    if (ok && eh_redirecionado) {
        mem->desconto_prox_mes++;
        mem->pendentes++;
    }

    sem_post(&mem->semaforo);
    return ok;
}

void fechar_shm_municipio(MemoriaMunicipio *mem, int id_mun, int remover) {
    char nome_shm[64];
    montar_nome_shm(nome_shm, sizeof(nome_shm), id_mun);

    if (mem != NULL) {
        if (remover) {
            sem_destroy(&mem->semaforo);
        }
        munmap(mem, sizeof(MemoriaMunicipio));
    }

    if (remover) {
        shm_unlink(nome_shm);
    }
}