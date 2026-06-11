/* ============================================================
 * VERSAO SEQUENCIAL - Ordenacao por Bubble Sort (troca simples)
 *
 * Ordena um vetor inicializado no PIOR CASO (ordem decrescente)
 * e mede o tempo gasto. Serve de base (T1) para o calculo de
 * speed up e eficiencia das versoes paralelas.
 *
 * Compilar: gcc -O2 -o sequencial sequencial.c
 * Executar: ./sequencial
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

#define ARRAY_SIZE 1000000   /* testar tambem com 10000 e 100000 */

/* Bubble Sort: ordenacao por troca simples */
void bs(int n, int *vetor)
{
    int c = 0, d, troca, trocou = 1;

    while (c < (n - 1) && trocou) {
        trocou = 0;
        for (d = 0; d < n - c - 1; d++)
            if (vetor[d] > vetor[d + 1]) {
                troca        = vetor[d];
                vetor[d]     = vetor[d + 1];
                vetor[d + 1] = troca;
                trocou       = 1;
            }
        c++;
    }
}

int main(void)
{
    int *vetor = malloc(sizeof(int) * ARRAY_SIZE);
    int i;

    /* inicializa no pior caso para ordenacao (ordem decrescente) */
    for (i = 0; i < ARRAY_SIZE; i++)
        vetor[i] = ARRAY_SIZE - i;

    struct timeval ini, fim;
    gettimeofday(&ini, NULL);

    bs(ARRAY_SIZE, vetor);                       /* ordena */

    gettimeofday(&fim, NULL);
    double tempo = (fim.tv_sec  - ini.tv_sec)
                 + (fim.tv_usec - ini.tv_usec) / 1.0e6;

    /* verificacao simples da ordenacao */
    int ordenado = 1;
    for (i = 0; i < ARRAY_SIZE - 1; i++)
        if (vetor[i] > vetor[i + 1]) { ordenado = 0; break; }

    printf("N=%d  tempo=%.3f s  ordenado=%s\n",
           ARRAY_SIZE, tempo, ordenado ? "SIM" : "NAO");

    free(vetor);
    return 0;
}