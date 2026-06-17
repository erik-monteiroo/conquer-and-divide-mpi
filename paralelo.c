/* ============================================================
 * VERSAO PARALELA - Divisao e Conquista com MPI (SPMD)
 *
 * Modelo: arvore binaria COMPLETA indexada como um heap.
 *   - rank 0 e a raiz e gera o vetor (pior caso)
 *   - filhos de um no:  esquerda = 2*rank+1   direita = 2*rank+2
 *   - pai de um no:     (rank-1)/2
 *
 * Os NOS INTERNOS apenas DIVIDEM (enviam as duas metades aos
 * filhos, recebem de volta ordenadas e INTERCALAM). As FOLHAS
 * CONQUISTAM (Bubble Sort).
 *
 * Observacao importante (base para comparacao):
 *   Nesta versao um no interno fica OCIOSO enquanto seus filhos
 *   ordenam. Como o Bubble Sort domina o custo, metade dos
 *   processos (os internos) fica praticamente parada -> esta e a
 *   versao "nao balanceada", comparada depois com a balanceada.
 *
 * Para np = 1, 3, 7, 15, 31 a arvore fica completa e usa todos
 * os processos alocados.
 *
 * Compilar: mpicc -O2 -o paralelo paralelo.c
 * Executar: mpirun -np 7 ./paralelo
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <float.h>
#include <mpi.h>

#define ARRAY_SIZE 1000000   /* testar tambem com 10000 e 100000 */
#define PERFIL              1 /* 1 = imprime tempo/tamanho por processo (analise de carga) */
#define EXPORTA_CSV         1 /* 1 = raiz grava arvore_np<np>.csv para desenhar a arvore */

/* Bubble Sort: ordenacao por troca simples */
void bs(int n, int *vetor)
{
    int c = 0, d, troca, trocou = 1;
    while (c < (n - 1) && trocou) {
        trocou = 0;
        for (d = 0; d < n - c - 1; d++)
            if (vetor[d] > vetor[d + 1]) {
                troca = vetor[d]; vetor[d] = vetor[d + 1]; vetor[d + 1] = troca;
                trocou = 1;
            }
        c++;
    }
}

/* Intercala as duas metades JA ORDENADAS de 'vetor':
 * faixa [0, meio) com faixa [meio, tam). Devolve novo vetor. */
int *intercala(int *vetor, int tam)
{
    int *aux = malloc(sizeof(int) * tam);
    int meio = tam / 2;
    int i1 = 0, i2 = meio, k = 0;

    while (i1 < meio && i2 < tam)
        aux[k++] = (vetor[i1] <= vetor[i2]) ? vetor[i1++] : vetor[i2++];
    while (i1 < meio) aux[k++] = vetor[i1++];
    while (i2 < tam)  aux[k++] = vetor[i2++];

    return aux;
}

/* nivel do no na arvore (raiz = 0) - usado so para o perfil */
int nivel(int rank) { int l = 0; rank++; while (rank > 1) { rank >>= 1; l++; } return l; }

int main(int argc, char **argv)
{
    int my_rank, size;
    MPI_Status status;

    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &my_rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    int pai       = (my_rank - 1) / 2;
    int filho_esq = 2 * my_rank + 1;
    int filho_dir = 2 * my_rank + 2;

    int *vetor;
    int  tam_vetor;
    double t_ini = 0.0;

    int eh_folha = (filho_esq >= size);   /* sem filhos no comunicador -> conquista */

    /* tempos locais separados por etapa (0 quando nao se aplica ao papel) */
    double t_bubble = 0.0;   /* folha:   tempo puro de Bubble Sort           */
    double t_wait   = 0.0;   /* interno: tempo bloqueado esperando os filhos */
    double t_merge  = 0.0;   /* interno: tempo do intercala                  */
    double t_comm   = 0.0;   /* qualquer: troca de mensagens com o pai       */
    double t0;

    /* -------------------- recebe o vetor -------------------- */
    if (my_rank != 0) {                 /* tenho pai: recebo a fatia do pai */
        t0 = MPI_Wtime();
        MPI_Probe(pai, 0, MPI_COMM_WORLD, &status);     /* descubro o tamanho */
        MPI_Get_count(&status, MPI_INT, &tam_vetor);
        vetor = malloc(sizeof(int) * tam_vetor);
        MPI_Recv(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD, &status);
        t_comm += MPI_Wtime() - t0;
    } else {                            /* sou a raiz: gero o vetor inicial */
        tam_vetor = ARRAY_SIZE;
        vetor = malloc(sizeof(int) * tam_vetor);
        for (int i = 0; i < tam_vetor; i++)
            vetor[i] = tam_vetor - i;   /* pior caso (ordem decrescente) */
        t_ini = MPI_Wtime();            /* dispara o cronometro */
    }

    /* ----------------- dividir ou conquistar? -----------------
     * Divide enquanto houver filhos alocados no comunicador. */
    if (!eh_folha) {
        int meio = tam_vetor / 2;

        /* envia as duas metades aos filhos */
        t0 = MPI_Wtime();
        MPI_Send(&vetor[0],    meio,             MPI_INT, filho_esq, 0, MPI_COMM_WORLD);
        MPI_Send(&vetor[meio], tam_vetor - meio, MPI_INT, filho_dir, 0, MPI_COMM_WORLD);
        t_comm += MPI_Wtime() - t0;

        /* recebe as metades ja ordenadas (no ocioso esperando os filhos) */
        t0 = MPI_Wtime();
        MPI_Recv(&vetor[0],    meio,             MPI_INT, filho_esq, 0, MPI_COMM_WORLD, &status);
        MPI_Recv(&vetor[meio], tam_vetor - meio, MPI_INT, filho_dir, 0, MPI_COMM_WORLD, &status);
        t_wait += MPI_Wtime() - t0;

        /* intercala as duas metades em um unico vetor ordenado */
        t0 = MPI_Wtime();
        int *ord = intercala(vetor, tam_vetor);
        free(vetor);
        vetor = ord;
        t_merge += MPI_Wtime() - t0;
    } else {
        t0 = MPI_Wtime();
        bs(tam_vetor, vetor);           /* FOLHA: conquista com Bubble Sort */
        t_bubble += MPI_Wtime() - t0;
    }

#if PERFIL
    if (eh_folha)
        fprintf(stderr, "[perfil] rank=%2d nivel=%d FOLHA   tam=%8d bubble=%.3fs comm=%.3fs\n",
                my_rank, nivel(my_rank), tam_vetor, t_bubble, t_comm);
    else
        fprintf(stderr, "[perfil] rank=%2d nivel=%d INTERNO tam=%8d espera=%.3fs merge=%.3fs comm=%.3fs\n",
                my_rank, nivel(my_rank), tam_vetor, t_wait, t_merge, t_comm);
#endif

    /* ----------------- devolve ao pai ----------------- */
    if (my_rank != 0) {
        t0 = MPI_Wtime();
        MPI_Send(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD);
        t_comm += MPI_Wtime() - t0;
    }

    /* ------------- estatisticas agregadas na raiz -------------
     * Valores neutros para nao-folhas nao poluirem MIN/MAX. */
    int    meu_nivel        = nivel(my_rank);
    int    nivel_folha_min_send = eh_folha ? meu_nivel : INT_MAX;   /* p/ MIN */
    int    nivel_folha_max_send = eh_folha ? meu_nivel : -1;        /* p/ MAX */
    int    tam_folha_min_send   = eh_folha ? tam_vetor : INT_MAX;   /* p/ MIN */
    int    tam_folha_max_send   = eh_folha ? tam_vetor : -1;        /* p/ MAX (so folhas) */
    double tb_min_send          = eh_folha ? t_bubble  : DBL_MAX;   /* p/ MIN */

    int    n_folhas, prof_max, nivel_folha_min, nivel_folha_max, tam_folha_min, tam_folha_max;
    double tbubble_max, tbubble_min, tbubble_soma, twait_max;

    MPI_Reduce(&eh_folha,            &n_folhas,        1, MPI_INT,    MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&meu_nivel,           &prof_max,        1, MPI_INT,    MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&nivel_folha_min_send,&nivel_folha_min, 1, MPI_INT,    MPI_MIN, 0, MPI_COMM_WORLD);
    MPI_Reduce(&nivel_folha_max_send,&nivel_folha_max, 1, MPI_INT,    MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&tam_folha_min_send,  &tam_folha_min,   1, MPI_INT,    MPI_MIN, 0, MPI_COMM_WORLD);
    MPI_Reduce(&tam_folha_max_send,  &tam_folha_max,   1, MPI_INT,    MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&t_bubble,            &tbubble_max,     1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&tb_min_send,         &tbubble_min,     1, MPI_DOUBLE, MPI_MIN, 0, MPI_COMM_WORLD);
    MPI_Reduce(&t_bubble,            &tbubble_soma,    1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&t_wait,              &twait_max,       1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

#if EXPORTA_CSV
    /* ------ coleta os dados de cada no na raiz para desenhar a arvore ------
     * Todos os processos chamam o Gather (coletiva); so a raiz aloca buffers. */
    int    *tam_arr = NULL, *folha_arr = NULL, *niv_arr = NULL;
    double *tb_arr  = NULL, *tw_arr    = NULL;
    if (my_rank == 0) {
        tam_arr   = malloc(sizeof(int)    * size);
        folha_arr = malloc(sizeof(int)    * size);
        niv_arr   = malloc(sizeof(int)    * size);
        tb_arr    = malloc(sizeof(double) * size);
        tw_arr    = malloc(sizeof(double) * size);
    }
    MPI_Gather(&tam_vetor, 1, MPI_INT,    tam_arr,   1, MPI_INT,    0, MPI_COMM_WORLD);
    MPI_Gather(&eh_folha,  1, MPI_INT,    folha_arr, 1, MPI_INT,    0, MPI_COMM_WORLD);
    MPI_Gather(&meu_nivel, 1, MPI_INT,    niv_arr,   1, MPI_INT,    0, MPI_COMM_WORLD);
    MPI_Gather(&t_bubble,  1, MPI_DOUBLE, tb_arr,    1, MPI_DOUBLE, 0, MPI_COMM_WORLD);
    MPI_Gather(&t_wait,    1, MPI_DOUBLE, tw_arr,    1, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    if (my_rank == 0) {
        char nome[64];
        snprintf(nome, sizeof(nome), "arvore_np%d.csv", size);
        FILE *f = fopen(nome, "w");
        if (f) {
            fprintf(f, "rank,pai,nivel,tam,papel,bubble,espera\n");
            for (int r = 0; r < size; r++)
                fprintf(f, "%d,%d,%d,%d,%s,%.6f,%.6f\n",
                        r, (r == 0) ? -1 : (r - 1) / 2, niv_arr[r], tam_arr[r],
                        folha_arr[r] ? "folha" : "interno", tb_arr[r], tw_arr[r]);
            fclose(f);
            printf("arvore exportada em %s\n", nome);
        } else {
            fprintf(stderr, "aviso: nao consegui escrever %s\n", nome);
        }
        free(tam_arr); free(folha_arr); free(niv_arr); free(tb_arr); free(tw_arr);
    }
#endif

    if (my_rank == 0) {
        double t_fim = MPI_Wtime();
        int ok = 1;
        for (int i = 0; i < tam_vetor - 1; i++)
            if (vetor[i] > vetor[i + 1]) { ok = 0; break; }

        printf("np=%d  N=%d  tempo=%.3f s  ordenado=%s\n",
               size, tam_vetor, t_fim - t_ini, ok ? "SIM" : "NAO");

        double razao_tam   = (tam_folha_min > 0)     ? (double)tam_folha_max / tam_folha_min : 0.0;
        double razao_tempo = (tbubble_min  > 0.0)    ? tbubble_max / tbubble_min             : 0.0;
        double t_ideal     = (n_folhas     > 0)      ? tbubble_soma / n_folhas               : 0.0;
        const char *forma  = (nivel_folha_min == nivel_folha_max) ? "completa" : "incompleta";

        printf("=== ESTATISTICAS (np=%d  N=%d) ===\n", size, tam_vetor);
        printf("folhas=%d  internos=%d  profundidade=%d\n",
               n_folhas, size - n_folhas, prof_max);
        printf("niveis das folhas: min=%d max=%d   (arvore %s)\n",
               nivel_folha_min, nivel_folha_max, forma);
        printf("maior folha: tam=%d  bubble=%.3fs\n", tam_folha_max, tbubble_max);
        printf("menor folha: tam=%d  bubble=%.3fs\n", tam_folha_min, tbubble_min);
        printf("desbalanceamento folhas (max/min): tam=%.2fx  tempo=%.2fx\n",
               razao_tam, razao_tempo);
        printf("caminho critico (maior folha): %.3fs\n", tbubble_max);
        printf("trabalho total bubble (soma das folhas): %.3fs\n", tbubble_soma);
        printf("tempo ideal balanceado (soma/folhas): %.3fs\n", t_ideal);
        printf("maior espera de no interno: %.3fs\n", twait_max);
        printf("tempo real total: %.3fs\n", t_fim - t_ini);
    }

    free(vetor);
    MPI_Finalize();
    return 0;
}