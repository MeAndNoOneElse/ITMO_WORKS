#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Генерация графиков для отчёта по УИР 2 (вариант 43/2/19):
  - graphics/stationary_probabilities.png : стационарные вероятности состояний
    марковских цепей СИСТЕМЫ_1 и СИСТЕМЫ_2;
  - graphics/sravnenie_sistem.png : сравнительный анализ характеристик
    функционирования двух систем.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

import model_uir2 as mod

# Расчет моделей
s1, tr1, alpha1, k1, p1 = mod.build_system1()
pi1, _ = mod.stationary(s1, tr1)
c1 = mod.char_system1(pi1, s1, alpha1, k1, p1)

s2, tr2, h_params = mod.build_system2()
pi2, _ = mod.stationary(s2, tr2)
c2 = mod.char_system2(pi2, s2, h_params)

GRAPHICS = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "graphics"))
os.makedirs(GRAPHICS, exist_ok=True)

plt.rcParams.update({
    "font.size": 10,
    "axes.titlesize": 11,
    "axes.labelsize": 10,
    "figure.dpi": 200,
})

# ---------------------------------------------------------------
# 1. График стационарных вероятностей
# ---------------------------------------------------------------
# Увеличена высота с 4.2 до 5.2, чтобы повернутые подписи x-tick не наезжали на подпись оси
fig, axes = plt.subplots(1, 2, figsize=(11.5, 5.2))

# СИСТЕМА_1
ax = axes[0]
labels1 = [mod.state_label_s1(s) for s in s1]
bars1 = ax.bar(range(len(s1)), pi1, color="#4c78a8", edgecolor="black", linewidth=0.5)
ax.set_title("СИСТЕМА_1 (3 прибора, буферы 0/2/0): 16 состояний", fontsize=10.5, pad=12)
ax.set_xlabel("Состояние (n1, n2, n3)", labelpad=16, fontsize=10)
ax.set_ylabel("Стационарная вероятность $\\pi_i$", fontsize=10)
ax.set_xticks(range(len(s1)))
ax.set_xticklabels(labels1, rotation=60, ha="right", fontsize=8)
ax.grid(axis="y", linestyle="--", alpha=0.5)
ax.set_ylim(0, max(pi1) * 1.15)
for bar in bars1:
    y = bar.get_height()
    if y > 0.02:
        ax.text(bar.get_x() + bar.get_width()/2, y + 0.003, f"{y:.3f}", ha="center", va="bottom", fontsize=7)

# СИСТЕМА_2
ax = axes[1]
labels2 = [f"E{i+1}: {mod.state_label_s2(s)}" for i, s in enumerate(s2)]
bars2 = ax.bar(range(len(s2)), pi2, color="#e45756", edgecolor="black", linewidth=0.5)
ax.set_title("СИСТЕМА_2 (1 прибор, буфер 2, $H_{1.5}$): 7 состояний", fontsize=10.5, pad=12)
ax.set_xlabel("Состояние (n, фаза)", labelpad=16, fontsize=10)
ax.set_ylabel("Стационарная вероятность $\\pi_i$", fontsize=10)
ax.set_xticks(range(len(s2)))
ax.set_xticklabels(labels2, rotation=35, ha="right", fontsize=8.5)
ax.grid(axis="y", linestyle="--", alpha=0.5)
ax.set_ylim(0, max(pi2) * 1.15)
for bar in bars2:
    y = bar.get_height()
    ax.text(bar.get_x() + bar.get_width()/2, y + 0.01, f"{y:.4f}", ha="center", va="bottom", fontsize=7.5)

plt.tight_layout(pad=2.0)
p1_path = os.path.join(GRAPHICS, "stationary_probabilities.png")
fig.savefig(p1_path, dpi=200)
plt.close(fig)
print(f"Сохранен график: {p1_path}")

# ---------------------------------------------------------------
# 2. Сравнительный анализ характеристик систем
# ---------------------------------------------------------------
fig, ax = plt.subplots(figsize=(9.5, 4.8))

metrics = [
    ("Потери $P_{loss}$ (критерий б)", c1['system']['loss_prob'], c2['system']['loss_prob']),
    ("Загрузка $\\rho$ (средн.)", c1['system']['utilization_mean'], c2['system']['utilization_mean']),
    ("Длина очереди $L_q$", c1['system']['mean_queue'], c2['system']['mean_queue']),
    ("Число заявок $L$", c1['system']['mean_number'], c2['system']['mean_number']),
    ("Произв-ть $A_{eff}$, 1/с", c1['system']['throughput'], c2['system']['throughput']),
]

y_pos = range(len(metrics))
h = 0.35

labels = [m[0] for m in metrics]
v1 = [m[1] for m in metrics]
v2 = [m[2] for m in metrics]

b1 = ax.barh([y - h/2 for y in y_pos], v1, height=h, label="СИСТЕМА_1 (3 прибора, буферы 0/2/0)", color="#4c78a8", edgecolor="black")
b2 = ax.barh([y + h/2 for y in y_pos], v2, height=h, label="СИСТЕМА_2 (1 прибор, буфер 2, $H_{1.5}$)", color="#e45756", edgecolor="black")

ax.set_yticks(y_pos)
ax.set_yticklabels(labels, fontsize=9.5)
ax.invert_yaxis()
ax.set_xlabel("Значение характеристики", labelpad=10, fontsize=10)
ax.set_title("Сравнение характеристик СИСТЕМЫ_1 и СИСТЕМЫ_2 (вариант 43/2/19)", pad=14, fontsize=11)
ax.legend(loc="lower right", fontsize=9)
ax.grid(axis="x", linestyle="--", alpha=0.5)

for bar in b1:
    w = bar.get_width()
    ax.text(w + 0.03, bar.get_y() + bar.get_height()/2, f"{w:.3f}", va="center", ha="left", fontsize=8, color="#2b4c7e")

for bar in b2:
    w = bar.get_width()
    ax.text(w + 0.03, bar.get_y() + bar.get_height()/2, f"{w:.3f}", va="center", ha="left", fontsize=8, color="#a83232")

plt.tight_layout(pad=1.5)
p2_path = os.path.join(GRAPHICS, "sravnenie_sistem.png")
fig.savefig(p2_path, dpi=200)
plt.close(fig)
print(f"Сохранен график: {p2_path}")
