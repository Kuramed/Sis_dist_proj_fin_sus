#ifndef SUS_COMUM_H
#define SUS_COMUM_H

#include <stddef.h>
#include <stdint.h>
#include <semaphore.h>

#define LIMITE_SERVICO 50
#define TAM_TEXTO      64
#define NUM_MUNICIPIOS 10

#define OP_LEITURA  1U   
#define OP_ESCRITA  2U   

typedef struct {
    uint32_t cpf;                  
    uint8_t  flag_op;              
    uint32_t estado;               
    uint32_t municipio;            
    int      tipo_evento;         
    char     servico[TAM_TEXTO];   
    uint32_t crc32;               
} Requisicao;

typedef struct {
    sem_t    semaforo;             
    int      id_municipio;        
    int      id_estado;            
    char     nome[32];             
    int      tem_vacina;           
    int      tem_consulta;         
    int      pessoas_atendidas;   
    int      vacinas_gastas;       
    int      consultas_gastas;    
    int      desconto_prox_mes;    
    int      pendentes;            
    int      online;              
} MemoriaMunicipio;

uint64_t montar_id64(uint64_t id43, uint32_t estado5, uint32_t mun16);
void     separar_id64(uint64_t id64, uint64_t *id43, uint32_t *estado5, uint32_t *mun16);
uint64_t hash_usuario_43bits(uint32_t cpf, const char *nome);

uint32_t calcular_crc32(const void *dados, size_t tamanho);
uint32_t crc32_requisicao(Requisicao req);

MemoriaMunicipio *abrir_shm_municipio(int id_mun, int criar);
int               registrar_atendimento_shm(MemoriaMunicipio *mem, int tipo_evento, int eh_redirecionado);
void              fechar_shm_municipio(MemoriaMunicipio *mem, int id_mun, int remover);

#endif