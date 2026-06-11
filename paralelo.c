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
#include <mpi.h>

#define ARRAY_SIZE 1000000   /* testar tambem com 10000 e 100000 */
#define PERFIL              1 /* 1 = imprime tempo/tamanho por processo (analise de carga) */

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

    /* -------------------- recebe o vetor -------------------- */
    if (my_rank != 0) {                 /* tenho pai: recebo a fatia do pai */
        MPI_Probe(pai, 0, MPI_COMM_WORLD, &status);     /* descubro o tamanho */
        MPI_Get_count(&status, MPI_INT, &tam_vetor);
        vetor = malloc(sizeof(int) * tam_vetor);
        MPI_Recv(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD, &status);
    } else {                            /* sou a raiz: gero o vetor inicial */
        tam_vetor = ARRAY_SIZE;
        vetor = malloc(sizeof(int) * tam_vetor);
        for (int i = 0; i < tam_vetor; i++)
            vetor[i] = tam_vetor - i;   /* pior caso (ordem decrescente) */
        t_ini = MPI_Wtime();            /* dispara o cronometro */
    }

    double t_calc = MPI_Wtime();        /* perfil: inicio do trabalho local */

    /* ----------------- dividir ou conquistar? -----------------
     * Divide enquanto houver filhos alocados no comunicador. */
    if (filho_esq < size) {
        int meio = tam_vetor / 2;

        /* envia as duas metades aos filhos */
        MPI_Send(&vetor[0],    meio,             MPI_INT, filho_esq, 0, MPI_COMM_WORLD);
        MPI_Send(&vetor[meio], tam_vetor - meio, MPI_INT, filho_dir, 0, MPI_COMM_WORLD);

        /* (no ocioso aqui ate os filhos devolverem) */

        /* recebe as metades ja ordenadas */
        MPI_Recv(&vetor[0],    meio,             MPI_INT, filho_esq, 0, MPI_COMM_WORLD, &status);
        MPI_Recv(&vetor[meio], tam_vetor - meio, MPI_INT, filho_dir, 0, MPI_COMM_WORLD, &status);

        /* intercala as duas metades em um unico vetor ordenado */
        int *ord = intercala(vetor, tam_vetor);
        free(vetor);
        vetor = ord;
    } else {
        bs(tam_vetor, vetor);           /* FOLHA: conquista com Bubble Sort */
    }

    t_calc = MPI_Wtime() - t_calc;

#if PERFIL
    fprintf(stderr, "[perfil] rank=%2d nivel=%d tam=%8d tempo_local=%.3f s %s\n",
            my_rank, nivel(my_rank), tam_vetor, t_calc,
            (filho_esq < size) ? "(interno: divide/intercala)" : "(folha: bubble sort)");
#endif

    /* ----------------- devolve ao pai / mostra ----------------- */
    if (my_rank != 0) {
        MPI_Send(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD);
    } else {
        double t_fim = MPI_Wtime();
        int ok = 1;
        for (int i = 0; i < tam_vetor - 1; i++)
            if (vetor[i] > vetor[i + 1]) { ok = 0; break; }
        printf("np=%d  N=%d  tempo=%.3f s  ordenado=%s\n",
               size, tam_vetor, t_fim - t_ini, ok ? "SIM" : "NAO");
    }

    free(vetor);
    MPI_Finalize();
    return 0;
}