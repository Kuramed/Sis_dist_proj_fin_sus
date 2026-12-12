# Sistema Distribuído de Saúde / SUS — Espírito Santo (`estado_es_socket` & `federacao_es_menu`)
> **Nota:** O diretório `coisas_antigas` foi removido do repositório por conter apenas versões obsoletas do código e arquivos de teste sem relevância para a execução final do projeto.
>
> ## Função do Trabalho

Este projeto implementa um simulador distribuído em **C (POSIX)** para a disciplina de **Sistemas Distribuídos**, modelando o atendimento de saúde (**vacinas** e **consultas**) nos **10 municípios do Espírito Santo** (com cotas iniciais de **50 vacinas** e **50 consultas** por município) e sua interação com a **Federação**.

Principais regras e recursos implementados:
* **Concorrência e Memória Compartilhada POSIX:** o servidor do Estado cria um segmento de memória compartilhada (`/sus_es_<id>`) com `shm_open` e `mmap`, protege o acesso concorrente com semáforo POSIX (`sem_t`) e atende conexões simultâneas via `fork()`.
* **Identificação sem cadastro prévio:** gera um identificador de **64 bits** (`43 bits ID/hash do CPF | 5 bits Estado | 16 bits Município`) a partir do CPF (32 bits) e deriva automaticamente o município de origem (`1..10`) pelo dígito anterior ao último do CPF quando a origem não é informada explicitamente.
* **Atendimento local, intermunicipal e balanceamento:**
  * Se o município de destino `Y` tem saldo, realiza o atendimento.
  * Se `Y` esgota e o paciente vem de outro município (`origem X != destino Y`), expande dinamicamente a capacidade daquele serviço em `Y` (`+= 1`) e registra débito para a `VIRADA_MES` em `X`.
  * Se `Y` esgota e o paciente é local (`origem X == destino Y`), informa que o serviço está esgotado e consulta um grafo de distâncias dos 10 municípios do ES (Dijkstra) para indicar o município mais próximo com saldo disponível.
* **Virada de mês (`VIRADA_MES`):** desconta das cotas base (`50`) de cada município de origem os débitos intermunicipais acumulados, reiniciando os contadores do novo ciclo.
* **Adaptabilidade na apresentação:** inclui normalização de separadores (`|`, `;`, `,`) e limpeza de tokens no processamento de comandos para facilitar ajustes rápidos caso o formato enviado pela Federação do professor varie na hora da avaliação.

---

## Estrutura dos Códigos

* **`estado_es_socket.c` (Servidor do Estado — ES):**
  * Inicializa e gerencia a memória compartilhada POSIX (`EstadoSHM`) com os 10 municípios do Espírito Santo, o grafo de distâncias entre eles e o semáforo `sem_t`.
  * Abre um socket TCP (`socket`, `bind`, `listen`, `accept`) e faz `fork()` a cada requisição recebida (com tratamento de `SIGCHLD` via `waitpid` para evitar processos zumbis).
  * Interpreta comandos (`ATENDER`, `ESGOTAR`, `STATUS`, `VIRADA_MES`, `RESET`), aplica as regras de cota/balanceamento/grafo, monta o retorno com o ID de 64 bits e exibe a tabela atualizada dos municípios no terminal.
* **`federacao_es_menu.c` (Cliente / Simulador da Federação):**
  * Mantém uma fila dinâmica de requisições (`malloc`, `realloc` e `free`, sem limite fixo) para montar lotes de testes ou comandos avulsos.
  * Dispara as requisições enfileiradas em paralelo via `fork()`, abrindo conexões TCP com o servidor do Estado e exibindo o que cada processo filho enviou e recebeu.
  * Permite consultar `STATUS`, aplicar `VIRADA_MES` e executar `RESET` diretamente no servidor.
* **`Makefile`:**
  * Automatiza a compilação (`make`) e a limpeza (`make clean`) dos binários `estado_es_socket` e `federacao_es_menu` com as flags `-pthread` e `-lrt`.

---

## Como Compilar e Executar

### 1. Compilar
No terminal (dentro da pasta do projeto):

```bash
make
```
2. Executar o Servidor do Estado (ES),
Informe <id_estado> e <porta> (padrão: 1 e 9000):

```bash
./estado_es_socket 1 9000

```
3. Executar o Menu da Federação (em outro terminal),
Informe <ip_servidor> e <porta> (padrão: 127.0.0.1 e 9000):

```bash
./federacao_es_menu 127.0.0.1 9000

```
