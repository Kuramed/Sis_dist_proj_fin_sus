#include <stdint.h>
#include <semaphore.h>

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

typedef struct {
    sem_t    semaforo;            
    int      id_municipio;
    int      id_estado;
    int      tem_vacina;          
    int      tem_consulta;         
    int      usados_vacina;        
    int      usados_consulta;     
    int      desconto_prox_mes;    
    int      pendentes;            
    int      online;              
} MemoriaMunicipio;