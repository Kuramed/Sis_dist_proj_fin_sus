/* sus_rpc.x */
struct ReqRPC {
    unsigned int cpf;
    unsigned int flag_op;       /* 2 bits: 1 = leitura, 2 = escrita */
    unsigned int estado_origem; /* 5 bits */
    unsigned int mun_origem;    /* 16 bits */
    int tipo_evento;            /* 1 = vacina, 2 = consulta */
    string servico<64>;
    string nome_usuario<64>;
    unsigned int crc32;
};

struct RespRPC {
    unsigned hyper id64;        /* retorno de 64 bits (43 ID | 5 E | 16 M) */
    int status;                 /* 1 = atendido local, 2 = redirecionado, 0 = erro */
    unsigned int mun_atendimento;
    string mensagem<160>;
};

program SUS_ESTADO_PROG {
    version SUS_ESTADO_VERS {
        RespRPC PROCESSAR_REQ(ReqRPC) = 1;
        int CONSULTAR_PENDENCIAS(int estado_id) = 2;
        string RELATORIO_MUNICIPIOS(int estado_id) = 3;
    } = 1;
} = 0x20000001;