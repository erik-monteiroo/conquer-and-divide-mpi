/* ============================================================
 * VERSAO PARALELA BALANCEADA - Divisao e Conquista com MPI
 *
 * Diferenca para a versao base (paralelo.c):
 *   Na versao base os nos internos ficam OCIOSOS enquanto os
 *   filhos ordenam. Aqui cada no GUARDA PARA SI uma fatia de
 *   tamanho ~ N/P e a ordena com Bubble Sort, repassando o
 *   restante aos filhos PROPORCIONALMENTE ao tamanho de cada
 *   sub-arvore. Resultado: TODOS os P processos participam da
 *   conquista com carga praticamente igual (~N/P elementos),
 *   em vez de apenas as folhas.
 *
 * Por que isso ganha desempenho:
 *   O Bubble Sort tem custo O(n^2). Na versao base, com np=31,
 *   apenas 16 folhas ordenam, cada uma N/16  -> custo ~(N/16)^2.
 *   Na versao balanceada os 31 processos ordenam N/31 cada
 *   -> custo ~(N/31)^2, ~3.7x menor. Fatias menores = menos
 *   trabalho quadratico total no caminho critico.
 *
 * Compilar: mpicc -O2 -o paralelo_bal paralelo_balanceado.c
 * Executar: mpirun -np 7 ./paralelo_bal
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

/* numero de nos na sub-arvore com raiz em 'r', para P processos */
int tam_subarvore(int r, int P)
{
    if (r >= P) return 0;
    return 1 + tam_subarvore(2 * r + 1, P) + tam_subarvore(2 * r + 2, P);
}

/* intercala duas faixas contiguas JA ORDENADAS [a,b) e [b,c),
 * gravando o resultado ordenado de volta em vetor[a..c). */
void merge2(int *vetor, int a, int b, int c)
{
    int n = c - a;
    if (n <= 0) return;
    int *aux = malloc(sizeof(int) * n);
    int i = a, j = b, k = 0;
    while (i < b && j < c)
        aux[k++] = (vetor[i] <= vetor[j]) ? vetor[i++] : vetor[j++];
    while (i < b) aux[k++] = vetor[i++];
    while (j < c) aux[k++] = vetor[j++];
    for (k = 0; k < n; k++) vetor[a + k] = aux[k];
    free(aux);
}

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
    int S         = tam_subarvore(my_rank, size);   /* nos na minha sub-arvore */

    int *vetor;
    int  tam_vetor;
    double t_ini = 0.0;

    /* -------------------- recebe o vetor -------------------- */
    if (my_rank != 0) {
        MPI_Probe(pai, 0, MPI_COMM_WORLD, &status);
        MPI_Get_count(&status, MPI_INT, &tam_vetor);
        vetor = malloc(sizeof(int) * tam_vetor);
        MPI_Recv(vetor, tam_vetor, MPI_INT, pai, 0, MPI_COMM_WORLD, &status);
    } else {
        tam_vetor = ARRAY_SIZE;
        vetor = malloc(sizeof(int) * tam_vetor);
        for (int i = 0; i < tam_vetor; i++)
            vetor[i] = tam_vetor - i;   /* pior caso */
        t_ini = MPI_Wtime();
    }

    /* minha fatia local ~ N/P (a parte que EU mesmo vou ordenar) */
    int own = tam_vetor / S;

    int left_count = 0, right_count = 0;
    double t_calc = MPI_Wtime();

    if (filho_esq < size) {                 /* sou no interno: divido E trabalho */
        int R  = tam_vetor - own;           /* o que sobra para os filhos */
        int Ls = tam_subarvore(filho_esq, size);
        int Rs = (filho_dir < size) ? tam_subarvore(filho_dir, size) : 0;

        /* divide o restante proporcionalmente ao tamanho das sub-arvores */
        left_count  = (Ls + Rs) ? (int)((long)R * Ls / (Ls + Rs)) : R;
        right_count = R - left_count;

        /* envia as fatias aos filhos */
        MPI_Send(&vetor[own], left_count, MPI_INT, filho_esq, 0, MPI_COMM_WORLD);
        if (right_count > 0)
            MPI_Send(&vetor[own + left_count], right_count, MPI_INT,
                     filho_dir, 0, MPI_COMM_WORLD);

        /* enquanto os filhos ordenam, EU ordeno minha fatia (sem ociosidade) */
        bs(own, vetor);

        /* recebe as fatias ja ordenadas de volta */
        MPI_Recv(&vetor[own], left_count, MPI_INT, filho_esq, 0, MPI_COMM_WORLD, &status);
        if (right_count > 0)
            MPI_Recv(&vetor[own + left_count], right_count, MPI_INT,
                     filho_dir, 0, MPI_COMM_WORLD, &status);

        /* intercala as 3 faixas ordenadas:
         *   minha [0,own)  +  esquerda  +  direita                       */
        merge2(vetor, 0, own,                own + left_count);
        merge2(vetor, 0, own + left_count,   tam_vetor);
    } else {
        bs(tam_vetor, vetor);               /* FOLHA: ordena tudo */
    }

    t_calc = MPI_Wtime() - t_calc;

#if PERFIL
    int meu_trabalho = (filho_esq < size) ? own : tam_vetor;
    fprintf(stderr, "[perfil] rank=%2d nivel=%d ordenou=%8d elem  tempo_local=%.3f s\n",
            my_rank, nivel(my_rank), meu_trabalho, t_calc);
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