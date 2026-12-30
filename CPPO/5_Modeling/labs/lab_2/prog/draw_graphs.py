#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Построение размеченных графов переходов марковских процессов:
  - graphics/graph_system_2.png: размеченный граф переходов для СИСТЕМЫ_2 (7 состояний)
  - graphics/graph_system_1.png: размеченный граф переходов для СИСТЕМЫ_1 (16 состояний)
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.patches as patches

GRAPHICS = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "graphics"))
os.makedirs(GRAPHICS, exist_ok=True)

# ===========================================================================
# 1. СИСТЕМА_2 (7 состояний, M/H2/1/2)
# ===========================================================================
def draw_graph_system2():
    # Увеличенная высота фигуры, чтобы подпись и пояснения не наезжали на граф
    fig, ax = plt.subplots(figsize=(10.5, 6.2), dpi=300)
    ax.set_xlim(-1, 11)
    ax.set_ylim(-4.8, 3.8)
    ax.axis("off")

    coords = {
        "E1": (0.5, 0.0),
        "E2": (3.5, 1.8),
        "E3": (3.5, -1.8),
        "E4": (6.5, 1.8),
        "E5": (6.5, -1.8),
        "E6": (9.5, 1.8),
        "E7": (9.5, -1.8),
    }

    labels = {
        "E1": "$E_1$\n(0)",
        "E2": "$E_2$\n(1, $\Phi_1$)",
        "E3": "$E_3$\n(1, $\Phi_2$)",
        "E4": "$E_4$\n(2, $\Phi_1$)",
        "E5": "$E_5$\n(2, $\Phi_2$)",
        "E6": "$E_6$\n(3, $\Phi_1$)",
        "E7": "$E_7$\n(3, $\Phi_2$)",
    }

    colors = {
        "E1": "#e8e8e8",
        "E2": "#d0e1f9", "E4": "#d0e1f9", "E6": "#d0e1f9",
        "E3": "#fce1d0", "E5": "#fce1d0", "E7": "#fce1d0",
    }

    r = 0.55
    for name, (x, y) in coords.items():
        circ = patches.Circle((x, y), r, facecolor=colors[name], edgecolor="black", linewidth=1.5, zorder=4)
        ax.add_patch(circ)
        ax.text(x, y, labels[name], ha="center", va="center", fontsize=8.5, weight="bold", zorder=5)

    def draw_edge(p1, p2, text, rad=0.0, ha="center", va="center", color="#204a87", text_offset=(0, 0)):
        x1, y1 = coords[p1]
        x2, y2 = coords[p2]
        arrow = patches.FancyArrowPatch(
            (x1, y1), (x2, y2),
            connectionstyle=f"arc3,rad={rad}",
            arrowstyle="-|>,head_length=5,head_width=3",
            color=color, linewidth=1.2,
            shrinkA=r * 72 * 0.35, shrinkB=r * 72 * 0.35,
            zorder=3
        )
        ax.add_patch(arrow)
        mx = (x1 + x2) / 2 + text_offset[0]
        my = (y1 + y2) / 2 + text_offset[1]
        if rad != 0:
            dx = x2 - x1
            dy = y2 - y1
            mx -= rad * dy * 0.4
            my += rad * dx * 0.4
        ax.text(mx, my, text, fontsize=7.5, ha=ha, va=va,
                bbox=dict(boxstyle="round,pad=0.15", fc="white", ec="none", alpha=0.85),
                zorder=6, color=color)

    # Переходы из E1
    draw_edge("E1", "E2", "$\\lambda q$", rad=-0.08, text_offset=(-0.1, 0.15))
    draw_edge("E1", "E3", "$\\lambda(1-q)$", rad=0.08, text_offset=(-0.1, -0.15))

    # Завершение на E1
    draw_edge("E2", "E1", "$\\mu_1$", rad=-0.22, color="#c00", text_offset=(0, 0.2))
    draw_edge("E3", "E1", "$\\mu_2$", rad=0.22, color="#c00", text_offset=(0, -0.2))

    # Поступления заявок
    draw_edge("E2", "E4", "$\\lambda$", rad=-0.15, text_offset=(0, 0.15))
    draw_edge("E4", "E6", "$\\lambda$", rad=-0.15, text_offset=(0, 0.15))
    draw_edge("E3", "E5", "$\\lambda$", rad=0.15, text_offset=(0, -0.15))
    draw_edge("E5", "E7", "$\\lambda$", rad=0.15, text_offset=(0, -0.15))

    # Завершения E4 -> E2, E3
    draw_edge("E4", "E2", "$\\mu_1 q$", rad=-0.15, color="#c00", text_offset=(0, -0.15))
    draw_edge("E4", "E3", "$\\mu_1(1-q)$", rad=0.05, color="#c00", text_offset=(-0.25, 0.1))

    # Завершения E5 -> E2, E3
    draw_edge("E5", "E2", "$\\mu_2 q$", rad=-0.05, color="#c00", text_offset=(0.25, -0.1))
    draw_edge("E5", "E3", "$\\mu_2(1-q)$", rad=0.15, color="#c00", text_offset=(0, 0.15))

    # Завершения E6 -> E4, E5
    draw_edge("E6", "E4", "$\\mu_1 q$", rad=-0.15, color="#c00", text_offset=(0, -0.15))
    draw_edge("E6", "E5", "$\\mu_1(1-q)$", rad=0.05, color="#c00", text_offset=(-0.25, 0.1))

    # Завершения E7 -> E4, E5
    draw_edge("E7", "E4", "$\\mu_2 q$", rad=-0.05, color="#c00", text_offset=(0.25, -0.1))
    draw_edge("E7", "E5", "$\\mu_2(1-q)$", rad=0.15, color="#c00", text_offset=(0, 0.15))

    # Заголовок вверху
    ax.text(5.0, 3.4, "Размеченный граф переходов СИСТЕМЫ_2 ($M/H_2/1/2$)", fontsize=11, weight="bold", ha="center")

    # Поясняющая плашка смещена существенно вниз (y = -3.8), чтобы не наезжать на вершины и стрелки
    ax.text(5.0, -3.8,
            "Интенсивности переходов: поступление заявок $\\lambda = 0.4$ 1/с; обслуживание: $\\mu_1 = 0.1080$ 1/с (Ф1), $\\mu_2 = 0.0253$ 1/с (Ф2).\n"
            "При $n = 3$ (состояния $E_6, E_7$) накопитель полон ($r = 2$) — вновь поступающие заявки получают отказ и теряются.",
            fontsize=8.5, ha="center", va="center",
            bbox=dict(boxstyle="round,pad=0.4", fc="#f8f9fa", ec="#b0b0b0", lw=1))

    plt.tight_layout()
    out_path = os.path.join(GRAPHICS, "graph_system_2.png")
    fig.savefig(out_path, dpi=300)
    plt.close(fig)
    print("Сохранен граф СИСТЕМЫ_2:", out_path)


# ===========================================================================
# 2. СИСТЕМА_1 (16 состояний, 3 прибора, буферы 0/2/0)
# ===========================================================================
def draw_graph_system1():
    # Увеличенная высота фигуры и опускание плашки вниз
    fig, ax = plt.subplots(figsize=(11.5, 7.5), dpi=300)
    ax.set_xlim(-1, 11)
    ax.set_ylim(-2.6, 9.2)
    ax.axis("off")

    y_map = {(1, 1): 7.2, (1, 0): 4.8, (0, 1): 2.4, (0, 0): 0.0}
    x_map = {0: 0.8, 1: 3.6, 2: 6.4, 3: 9.2}

    coords = {}
    names = {}
    import model_uir2 as mod
    s1, _, _, _, _ = mod.build_system1()
    for i, s in enumerate(s1):
        n1, n2, n3 = s
        coords[s] = (x_map[n2], y_map[(n1, n3)])
        names[s] = f"$E_{{{i+1}}}$\n({n1},{n2},{n3})"

    r = 0.45
    for s, (x, y) in coords.items():
        circ = patches.Circle((x, y), r, facecolor="#eef3f8", edgecolor="#2b4c7e", linewidth=1.3, zorder=4)
        ax.add_patch(circ)
        ax.text(x, y, names[s], ha="center", va="center", fontsize=6.8, weight="bold", zorder=5)

    def draw_edge(s1_tuple, s2_tuple, text, rad=0.0, color="#204a87", text_offset=(0, 0)):
        x1, y1 = coords[s1_tuple]
        x2, y2 = coords[s2_tuple]
        arrow = patches.FancyArrowPatch(
            (x1, y1), (x2, y2),
            connectionstyle=f"arc3,rad={rad}",
            arrowstyle="-|>,head_length=4,head_width=2.5",
            color=color, linewidth=1.0,
            shrinkA=r * 72 * 0.35, shrinkB=r * 72 * 0.35,
            zorder=3
        )
        ax.add_patch(arrow)
        mx = (x1 + x2) / 2 + text_offset[0]
        my = (y1 + y2) / 2 + text_offset[1]
        if rad != 0:
            dx = x2 - x1
            dy = y2 - y1
            mx -= rad * dy * 0.35
            my += rad * dx * 0.35
        ax.text(mx, my, text, fontsize=6.5, ha="center", va="center",
                bbox=dict(boxstyle="round,pad=0.1", fc="white", ec="none", alpha=0.85),
                zorder=6, color=color)

    # 1. Переходы по прибору 2 (горизонтальные, между столбцами)
    for n1, n3 in [(0, 0), (0, 1), (1, 0), (1, 1)]:
        for n2 in range(3):
            draw_edge((n1, n2, n3), (n1, n2 + 1, n3), "$\\lambda_2$", rad=-0.12, color="#204a87")
            draw_edge((n1, n2 + 1, n3), (n1, n2, n3), "$\\mu$", rad=-0.12, color="#c00")

    # 2. Переходы по приборам 1 и 3 (внутри каждого столбца)
    for n2 in range(4):
        # Прибор 1: n1 = 0 -> n1 = 1
        draw_edge((0, n2, 0), (1, n2, 0), "$\\lambda_1$", rad=-0.15, color="#204a87")
        draw_edge((1, n2, 0), (0, n2, 0), "$\\mu$", rad=-0.15, color="#c00")

        draw_edge((0, n2, 1), (1, n2, 1), "$\\lambda_1$", rad=-0.15, color="#204a87")
        draw_edge((1, n2, 1), (0, n2, 1), "$\\mu$", rad=-0.15, color="#c00")

        # Прибор 3: n3 = 0 -> n3 = 1
        draw_edge((0, n2, 0), (0, n2, 1), "$\\lambda_3$", rad=0.15, color="#204a87")
        draw_edge((0, n2, 1), (0, n2, 0), "$\\mu$", rad=0.15, color="#c00")

        draw_edge((1, n2, 0), (1, n2, 1), "$\\lambda_3$", rad=0.15, color="#204a87")
        draw_edge((1, n2, 1), (1, n2, 0), "$\\mu$", rad=0.15, color="#c00")

    # Заголовок сверху
    ax.text(5.0, 8.6, "Размеченный граф переходов СИСТЕМЫ_1 (3 прибора, накопители 0/2/0)", fontsize=11, weight="bold", ha="center")

    # Плашка смещена глубоко вниз (y = -1.7), чтобы гарантировать полное отсутствие наложения
    ax.text(5.0, -1.7,
            "Интенсивности: $\\lambda_1 = 0.2$ 1/с (П1), $\\lambda_2 = 0.06$ 1/с (П2), $\\lambda_3 = 0.14$ 1/с (П3), $\\mu = 1/15$ 1/с.\n"
            "Горизонтальные переходы соответствуют прибору 2 (буфер 2), вертикальные — приборам 1 и 3 (буфер 0).\n"
            "При $n_d = K_d$ поступившая к прибору $d$ заявка получает отказ и теряется.",
            fontsize=8.0, ha="center", va="center",
            bbox=dict(boxstyle="round,pad=0.35", fc="#f8f9fa", ec="#b0b0b0", lw=1))

    plt.tight_layout()
    out_path = os.path.join(GRAPHICS, "graph_system_1.png")
    fig.savefig(out_path, dpi=300)
    plt.close(fig)
    print("Сохранен граф СИСТЕМЫ_1:", out_path)


if __name__ == "__main__":
    draw_graph_system2()
    draw_graph_system1()
