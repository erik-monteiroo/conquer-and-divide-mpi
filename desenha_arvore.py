#!/usr/bin/env python3
"""
Desenha a arvore de divisao e conquista a partir do CSV gerado pelo paralelo.c.

O paralelo.c (com EXPORTA_CSV=1) grava 'arvore_np<np>.csv' com as colunas:
    rank,pai,nivel,tam,papel,bubble,espera

Cada no e posicionado pelo seu indice de heap (robusto para arvores
incompletas, ex.: np=123). As folhas sao coloridas pela carga (tempo de
Bubble Sort) e a pior folha (caminho critico) recebe contorno destacado.

Uso:
    python desenha_arvore.py arvore_np7.csv
    python desenha_arvore.py arvore_np123.csv --out arvore.png --labels
"""
import argparse
import csv
import math
import os

import matplotlib
matplotlib.use("Agg")  # backend sem janela: so salva arquivo
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D


def ler_csv(caminho):
    nos = {}
    with open(caminho, newline="") as fp:
        for linha in csv.DictReader(fp):
            r = int(linha["rank"])
            nos[r] = {
                "rank": r,
                "pai": int(linha["pai"]),
                "nivel": int(linha["nivel"]),
                "tam": int(linha["tam"]),
                "folha": linha["papel"].strip() == "folha",
                "bubble": float(linha["bubble"]),
                "espera": float(linha["espera"]),
            }
    if not nos:
        raise SystemExit(f"CSV vazio ou invalido: {caminho}")
    return nos


def posicao(rank):
    """x em [0,1] e y=-nivel, a partir do indice de heap (arvore binaria)."""
    nivel = int(math.floor(math.log2(rank + 1)))
    idx_no_nivel = (rank + 1) - (2 ** nivel)
    x = (idx_no_nivel + 0.5) / (2 ** nivel)
    return x, -nivel


def desenhar(nos, saida, mostrar_labels):
    np_total = len(nos)
    raiz = nos[0]
    n_folhas = sum(1 for n in nos.values() if n["folha"])
    prof = max(n["nivel"] for n in nos.values())

    folhas = [n for n in nos.values() if n["folha"]]
    bubbles = [n["bubble"] for n in folhas]
    b_min = min(bubbles) if bubbles else 0.0
    b_max = max(bubbles) if bubbles else 0.0
    pior = max(folhas, key=lambda n: n["bubble"]) if folhas else None

    niv_folha_min = min(n["nivel"] for n in folhas) if folhas else 0
    niv_folha_max = max(n["nivel"] for n in folhas) if folhas else 0
    completa = niv_folha_min == niv_folha_max

    pos = {r: posicao(r) for r in nos}

    larg = max(8.0, 2 ** prof * 0.55)
    alt = max(4.0, (prof + 1) * 1.5)
    fig, ax = plt.subplots(figsize=(min(larg, 40), min(alt, 22)))

    # arestas pai -> filho
    for n in nos.values():
        if n["pai"] >= 0 and n["pai"] in pos:
            x0, y0 = pos[n["pai"]]
            x1, y1 = pos[n["rank"]]
            ax.plot([x0, x1], [y0, y1], color="#999999", lw=1.0, zorder=1)

    cmap = plt.get_cmap("YlOrRd")

    def cor(n):
        if not n["folha"]:
            return "#d9d9d9"  # interno: cinza
        if b_max > b_min:
            t = (n["bubble"] - b_min) / (b_max - b_min)
        else:
            t = 0.5
        return cmap(0.15 + 0.85 * t)

    tam_marcador = 900 if np_total <= 31 else (300 if np_total <= 127 else 80)
    for n in nos.values():
        x, y = pos[n["rank"]]
        borda = "black"
        lw = 0.8
        if pior is not None and n["rank"] == pior["rank"]:
            borda = "black"
            lw = 3.0
        ax.scatter([x], [y], s=tam_marcador, c=[cor(n)],
                   edgecolors=borda, linewidths=lw, zorder=3)
        if mostrar_labels:
            ax.annotate(f"r{n['rank']}\n{n['tam']}",
                        (x, y), ha="center", va="center",
                        fontsize=7, zorder=4)

    ax.scatter([], [], c="#d9d9d9", edgecolors="black",
               label="interno (divide/intercala)")
    leg = [
        Line2D([0], [0], marker="o", color="w", markerfacecolor="#d9d9d9",
               markeredgecolor="black", markersize=10,
               label="interno (divide/intercala)"),
        Line2D([0], [0], marker="o", color="w", markerfacecolor=cmap(0.85),
               markeredgecolor="black", markersize=10,
               label="folha (bubble sort)"),
        Line2D([0], [0], marker="o", color="w", markerfacecolor=cmap(0.95),
               markeredgecolor="black", markeredgewidth=3, markersize=10,
               label="pior folha (caminho critico)"),
    ]
    ax.legend(handles=leg, loc="upper right", fontsize=8, framealpha=0.9)

    if b_max > b_min:
        sm = plt.cm.ScalarMappable(cmap=cmap,
                                   norm=plt.Normalize(vmin=b_min, vmax=b_max))
        sm.set_array([])
        cb = fig.colorbar(sm, ax=ax, fraction=0.035, pad=0.02)
        cb.set_label("tempo de Bubble Sort na folha (s)")

    razao_tempo = (b_max / b_min) if b_min > 0 else float("nan")
    if completa:
        forma = "arvore completa"
    else:
        forma = "arvore INCOMPLETA: folhas em niveis %d-%d" % (niv_folha_min, niv_folha_max)

    linha1 = "Arvore divisao e conquista  |  np=%d  N=%d" % (np_total, raiz["tam"])
    linha2 = "folhas=%d  internos=%d  profundidade=%d  (%s)" % (
        n_folhas, np_total - n_folhas, prof, forma)
    if pior is not None:
        linha3 = "pior folha: r%d tam=%d bubble=%.3fs  desbalanceamento(tempo) = %.2fx" % (
            pior["rank"], pior["tam"], b_max, razao_tempo)
        titulo = linha1 + "\n" + linha2 + "\n" + linha3
    else:
        titulo = linha1 + "\n" + linha2
    ax.set_title(titulo, fontsize=10)
    ax.axis("off")
    fig.tight_layout()
    fig.savefig(saida, dpi=150, bbox_inches="tight")
    print(f"imagem salva em {saida}")


def main():
    ap = argparse.ArgumentParser(description="Desenha a arvore do paralelo.c (CSV -> PNG).")
    ap.add_argument("csv", help="arquivo arvore_np<np>.csv gerado pelo paralelo.c")
    ap.add_argument("--out", help="PNG de saida (padrao: mesmo nome do CSV com .png)")
    grupo = ap.add_mutually_exclusive_group()
    grupo.add_argument("--labels", dest="labels", action="store_true",
                       help="forca exibir rotulos (rank/tam) em todos os nos")
    grupo.add_argument("--no-labels", dest="labels", action="store_false",
                       help="oculta rotulos")
    ap.set_defaults(labels=None)
    args = ap.parse_args()

    nos = ler_csv(args.csv)
    saida = args.out or (os.path.splitext(args.csv)[0] + ".png")
    # auto: mostra rotulos so quando a arvore e pequena o bastante para caber
    mostrar = args.labels if args.labels is not None else (len(nos) <= 31)
    desenhar(nos, saida, mostrar)


if __name__ == "__main__":
    main()
