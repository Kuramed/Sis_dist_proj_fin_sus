#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <arpa/inet.h>
#include "sus_rpc.h"
#include "sus_comum.h"

int grafo_dist[NUM_MUNICIPIOS][NUM_MUNICIPIOS] = {
    {     0,     10,     25,     12, 999999, 999999, 999999, 999999, 999999, 999999}, 
    {    10,      0,     15, 999999,     20, 999999, 999999, 999999, 999999, 999999}, 
    {    25,     15,      0, 999999,     18,     30, 999999, 999999, 999999, 999999}, 
    {    12, 999999, 999999,      0,     22, 999999,     35, 999999, 999999, 999999}, 
    {999999,     20,     18,     22,      0,     12,     14,     28, 999999, 999999}, 
    {999999,     999999,     30, 999999,     12,      0, 999999,     16,     24, 999999}, 
    {999999, 999999, 999999,     35,     14, 999999,      0, 999999,     19,     27}, 
    {999999, 999999, 999999, 999999,     28,     16, 999999,      0,     11,     21}, 
    {999999, 999999, 999999, 999999,     999999,     24,     19,     11,      0,     13}, 
    {999999, 999999, 999999, 999999,     999999,     999999,     27,     21,     13,      0} 
};

MemoriaMunicipio *shm_mun[NUM_MUNICIPIOS] = {NULL};
pthread_mutex_t lock_estado = PTHREAD_MUTEX_INITIALIZER;
int pendencias_estado = 0;

int pode_atender_shm(MemoriaMunicipio *m, int tipo_evento) {
    if (!m) return 0;
    int ok = 0;
    sem_wait(&m->semaforo);
    if (tipo_evento == 1) {
        ok = (m->tem_vacina && m->vacinas_gastas < LIMITE_SERVICO);
    } else if (tipo_evento == 2) {
        ok = (m->tem_consulta && m->consultas_gastas < LIMITE_SERVICO);
    }
    sem_post(&m->semaforo);
    return ok;
}

void imprimir_resumo_shm(void) {
    int soma_pessoas = 0, soma_vac = 0, soma_cons = 0;
    printf("\n=== RESUMO DOS 10 MUNICIPIOS (LIMITE = %d POR SERVICO) ===\n", LIMITE_SERVICO);
    for (int i = 0; i < NUM_MUNICIPIOS; i++) {
        MemoriaMunicipio *m = shm_mun[i];
        if (!m) continue;
        sem_wait(&m->semaforo);
        printf("%-11s (ID %2d) | Pessoas: %2d | Vacinas: %2d/%d | Consultas: %2d/%d\n",
               m->nome, m->id_municipio,
               m->pessoas_atendidas,
               m->vacinas_gastas, LIMITE_SERVICO,
               m->consultas_gastas, LIMITE_SERVICO);
        soma_pessoas += m->pessoas_atendidas;
        soma_vac     += m->vacinas_gastas;
        soma_cons    += m->consultas_gastas;
        sem_post(&m->semaforo);
    }
    printf("---------------------------------------------------------------\n");
    printf("TOTAL ESTADO (%2d mun) | Pessoas: %2d | Vacinas: %2d/%d | Consultas: %2d/%d\n",
           NUM_MUNICIPIOS, soma_pessoas,
           soma_vac, LIMITE_SERVICO * NUM_MUNICIPIOS,
           soma_cons, LIMITE_SERVICO * NUM_MUNICIPIOS);
    printf("===============================================================\n\n");
    fflush(stdout);
}

void enviar_pacote_federal(const char *ip_fed, int porta_fed, int estado_id) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return;

    struct sockaddr_in serv;
    memset(&serv, 0, sizeof(serv));
    serv.sin_family = AF_INET;
    serv.sin_port = htons(porta_fed);
    inet_pton(AF_INET, ip_fed, &serv.sin_addr);

    int total_pessoas = 0, total_vac = 0, total_cons = 0;
    for (int i = 0; i < NUM_MUNICIPIOS; i++) {
        MemoriaMunicipio *m = shm_mun[i];
        if (!m) continue;
        sem_wait(&m->semaforo);
        total_pessoas += m->pessoas_atendidas;
        total_vac     += m->vacinas_gastas;
        total_cons    += m->consultas_gastas;
        sem_post(&m->semaforo);
    }

    pthread_mutex_lock(&lock_estado);
    int pend = pendencias_estado;
    pthread_mutex_unlock(&lock_estado);

    char msg[1024];
    int pos = snprintf(msg, sizeof(msg),
                       "ESTADO=%d;PESSOAS=%d;VACINAS_TOTAL=%d/%d;CONSULTAS_TOTAL=%d/%d;PENDENCIAS=%d | ",
                       estado_id, total_pessoas,
                       total_vac, LIMITE_SERVICO * NUM_MUNICIPIOS,
                       total_cons, LIMITE_SERVICO * NUM_MUNICIPIOS,
                       pend);

    for (int i = 0; i < NUM_MUNICIPIOS && pos < (int)sizeof(msg) - 48; i++) {
        MemoriaMunicipio *m = shm_mun[i];
        if (!m) continue;
        sem_wait(&m->semaforo);
        pos += snprintf(msg + pos, sizeof(msg) - (size_t)pos,
                        "M%d(P:%d,V:%d/%d,C:%d/%d)%s",
                        m->id_municipio,
                        m->pessoas_atendidas,
                        m->vacinas_gastas, LIMITE_SERVICO,
                        m->consultas_gastas, LIMITE_SERVICO,
                        (i < NUM_MUNICIPIOS - 1) ? "," : "\n");
        sem_post(&m->semaforo);
    }

    if (connect(sock, (struct sockaddr *)&serv, sizeof(serv)) < 0) {
        close(sock);
        printf("[ESTADO %d] Federal OFFLINE (pendencias=%d). Retido para sincronizar depois.\n",
               estado_id, pend);
        fflush(stdout);
        return;
    }

    send(sock, msg, strlen(msg), 0);
    close(sock);

    pthread_mutex_lock(&lock_estado);
    printf("[ESTADO %d] Enviado ao Federal: %s", estado_id, msg);
    pendencias_estado = 0;
    pthread_mutex_unlock(&lock_estado);
    fflush(stdout);
}

void *thread_envio_federal(void *arg) {
    (void)arg;
    while (1) {
        sleep(5);
        enviar_pacote_federal("127.0.0.1", 9000, 9);
    }
    return NULL;
}

int buscar_rota_municipio(int idx_orig, int tipo_evento) {
    if (pode_atender_shm(shm_mun[idx_orig], tipo_evento)) {
        return idx_orig + 1;
    }

    int melhor_id = -1;
    int menor_custo = 999999;

    for (int j = 0; j < NUM_MUNICIPIOS; j++) {
        if (j == idx_orig) continue;
        int custo = grafo_dist[idx_orig][j];
        if (custo < 999999 && pode_atender_shm(shm_mun[j], tipo_evento) && custo < menor_custo) {
            menor_custo = custo;
            melhor_id = j + 1;
        }
    }

    if (melhor_id < 0) {
        for (int j = 0; j < NUM_MUNICIPIOS; j++) {
            if (pode_atender_shm(shm_mun[j], tipo_evento)) {
                melhor_id = j + 1;
                break;
            }
        }
    }

    return melhor_id;
}

RespRPC *processar_req_1_svc(ReqRPC *req, struct svc_req *rqstp) {
    (void)rqstp;
    static RespRPC resp;
    static char msg_buf[160];
    resp.mensagem = msg_buf;

    Requisicao r_check;
    memset(&r_check, 0, sizeof(r_check));
    r_check.cpf = req->cpf;
    r_check.flag_op = (uint8_t)req->flag_op;
    r_check.estado = req->estado_origem;
    r_check.municipio = req->mun_origem;
    r_check.tipo_evento = req->tipo_evento;
    snprintf(r_check.servico, TAM_TEXTO, "%s", req->servico);

    if (crc32_requisicao(r_check) != req->crc32) {
        resp.id64 = 0;
        resp.status = 0;
        resp.mun_atendimento = 0;
        snprintf(msg_buf, sizeof(msg_buf), "ERRO: CRC32 invalido!");
        return &resp;
    }

    int mun_orig = (int)req->mun_origem;
    if (mun_orig < 1 || mun_orig > NUM_MUNICIPIOS) {
        resp.id64 = 0;
        resp.status = 0;
        resp.mun_atendimento = 0;
        snprintf(msg_buf, sizeof(msg_buf), "Municipio %d invalido (use 1 a 10)", mun_orig);
        return &resp;
    }

    int idx_orig = mun_orig - 1;
    int dest_id = buscar_rota_municipio(idx_orig, req->tipo_evento);
    uint64_t id_user = hash_usuario_43bits(req->cpf, req->nome_usuario);
    resp.id64 = montar_id64(id_user, req->estado_origem, (uint32_t)(dest_id > 0 ? dest_id : 0));
    resp.mun_atendimento = (unsigned int)(dest_id > 0 ? dest_id : 0);

    if (dest_id < 1) {
        resp.status = 0;
        snprintf(msg_buf, sizeof(msg_buf), "Sem servico/cota disponivel no grafo");
        return &resp;
    }

    int eh_redirecionado = (dest_id != mun_orig) ? 1 : 0;

    if ((req->flag_op & 0x03U) == OP_ESCRITA) {
        registrar_atendimento_shm(shm_mun[dest_id - 1], req->tipo_evento, eh_redirecionado);
        if (eh_redirecionado) {
            pthread_mutex_lock(&lock_estado);
            pendencias_estado++;
            pthread_mutex_unlock(&lock_estado);
        }
    }

    if (!eh_redirecionado) {
        resp.status = 1;
        snprintf(msg_buf, sizeof(msg_buf), "Atendido em Municipio%d (ID %d)", dest_id, dest_id);
    } else {
        resp.status = 2;
        snprintf(msg_buf, sizeof(msg_buf),
                 "Redirecionado de Municipio%d (%d) para Municipio%d (%d)",
                 mun_orig, mun_orig, dest_id, dest_id);
    }

    imprimir_resumo_shm();
    enviar_pacote_federal("127.0.0.1", 9000, (int)req->estado_origem);

    return &resp;
}

int *consultar_pendencias_1_svc(int *estado_id, struct svc_req *rqstp) {
    (void)estado_id;
    (void)rqstp;
    return &pendencias_estado;
}

char **relatorio_municipios_1_svc(int *estado_id, struct svc_req *rqstp) {
    (void)estado_id;
    (void)rqstp;
    static char rel[1024];
    static char *ptr;

    int pos = snprintf(rel, sizeof(rel), "\n--- RELATORIO DOS 10 MUNICIPIOS (SHM) ---\n");
    for (int i = 0; i < NUM_MUNICIPIOS && pos < (int)sizeof(rel) - 100; i++) {
        MemoriaMunicipio *m = shm_mun[i];
        if (!m) continue;
        sem_wait(&m->semaforo);
        pos += snprintf(rel + pos, sizeof(rel) - (size_t)pos,
                        "%-11s (ID %2d): Pessoas=%2d | Vacinas=%2d/%d | Consultas=%2d/%d\n",
                        m->nome, m->id_municipio,
                        m->pessoas_atendidas,
                        m->vacinas_gastas, LIMITE_SERVICO,
                        m->consultas_gastas, LIMITE_SERVICO);
        sem_post(&m->semaforo);
    }

    ptr = rel;
    return &ptr;
}

static void limpar_shm_ao_sair(int sig) {
    (void)sig;
    for (int i = 0; i < NUM_MUNICIPIOS; i++) {
        fechar_shm_municipio(shm_mun[i], i + 1, 1);
    }
    _exit(0);
}

__attribute__((constructor))
static void iniciar_shm_e_thread_federal(void) {
    signal(SIGINT, limpar_shm_ao_sair);
    signal(SIGTERM, limpar_shm_ao_sair);

    for (int i = 0; i < NUM_MUNICIPIOS; i++) {
        shm_mun[i] = abrir_shm_municipio(i + 1, 1);
    }

    pthread_t th;
    pthread_create(&th, NULL, thread_envio_federal, NULL);
    pthread_detach(th);
}