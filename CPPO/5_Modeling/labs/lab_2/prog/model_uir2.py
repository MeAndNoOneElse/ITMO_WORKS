#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Марковские модели систем массового обслуживания (УИР 2, вариант 43/2/19).

СИСТЕМА_1 (вариант N1 = 43):
  3 прибора, экспоненциальное обслуживание b = 15 с, mu = 1/15 1/с,
  ёмкости накопителей: 0/2/0 (K1 = 1, K2 = 3, K3 = 1),
  вероятности маршрутизации: p = (0.5, 0.15, 0.35).
  Пространство состояний: (n1, n2, n3), 16 состояний.

СИСТЕМА_2 (вариант N2 = 2):
  1 прибор, ёмкость накопителя: 2 (K = 3 заявки максимум: 1 на приборе + 2 в буфере),
  маршрутизация: p = 1.0 (одноканальная СМО),
  обслуживание: гиперэкспоненциальный закон H_{1,5} (v = 1.5, среднее b = 15 с).
  Двухфазная схема H2 со сбалансированными средними фаз:
    q*b1 = (1-q)*b2 = b / 2.
  Пространство состояний: (n, ph), 7 состояний.

Параметры потока (вариант группы NG = 19):
  lambda = 0.4 1/с, среднее время обслуживания b = 15.0 с.

Критерий эффективности: (б) — минимальные потери заявок P_loss.
"""

import math
import os

LAM = 0.4          # интенсивность потока заявок, 1/с
B = 15.0           # среднее время обслуживания, с
MU = 1.0 / B       # интенсивность обслуживания экспоненциальных приборов, 1/с


def gauss_solve(a, b):
    """Решение СЛАУ A x = b методом Гаусса с выбором главного элемента."""
    n = len(b)
    m = [list(row) + [b[i]] for i, row in enumerate(a)]
    for col in range(n):
        piv = max(range(col, n), key=lambda r: abs(m[r][col]))
        if abs(m[piv][col]) < 1e-13:
            raise ValueError(f"Вырожденная матрица в столбце {col}")
        m[col], m[piv] = m[piv], m[col]
        for r in range(col + 1, n):
            factor = m[r][col] / m[col][col]
            for c in range(col, n + 1):
                m[r][c] -= factor * m[col][c]
    x = [0.0] * n
    for r in range(n - 1, -1, -1):
        s = m[r][n] - sum(m[r][c] * x[c] for c in range(r + 1, n))
        x[r] = s / m[r][r]
    return x


def stationary(states, transitions):
    """Стационарное распределение pi: pi*Q = 0, sum(pi) = 1."""
    n = len(states)
    q = [[0.0] * n for _ in range(n)]
    for (i, j), rate in transitions.items():
        q[i][j] += rate
    for i in range(n):
        q[i][i] = -sum(q[i][j] for j in range(n) if j != i)
    # pi * Q = 0  <=>  Q^T * pi = 0; последнее уравнение заменяем sum(pi) = 1
    a = [[q[j][i] for j in range(n)] for i in range(n)]
    a[-1] = [1.0] * n
    b = [0.0] * (n - 1) + [1.0]
    return gauss_solve(a, b), q


# ---------------------------------------------------------------------------
# СИСТЕМА_1: 3 прибора, буферы 0/2/0, p = (0.5, 0.15, 0.35)
# ---------------------------------------------------------------------------

def build_system1():
    r = (0, 2, 0)
    k = tuple(1 + x for x in r)
    p = (0.5, 0.15, 0.35)
    alpha = [LAM * pi for pi in p]

    states = []
    for n1 in range(k[0] + 1):
        for n2 in range(k[1] + 1):
            for n3 in range(k[2] + 1):
                states.append((n1, n2, n3))
    idx = {s: i for i, s in enumerate(states)}
    tr = {}
    for s in states:
        i = idx[s]
        # приход к прибору d
        for d in range(3):
            if s[d] < k[d]:
                t = list(s)
                t[d] += 1
                j = idx[tuple(t)]
                tr[(i, j)] = tr.get((i, j), 0.0) + alpha[d]
        # завершение обслуживания прибором d
        for d in range(3):
            if s[d] > 0:
                t = list(s)
                t[d] -= 1
                j = idx[tuple(t)]
                tr[(i, j)] = tr.get((i, j), 0.0) + MU
    return states, tr, alpha, k, p


def char_system1(pi, states, alpha, k, p):
    res = {"devices": [], "system": {}}
    load_sys = 0.0
    loss_sys = 0.0
    throughput_sys = 0.0
    L_sys = 0.0
    Lq_sys = 0.0
    p0_dev = []

    for d in range(3):
        busy = sum(pi[i] for i, s in enumerate(states) if s[d] > 0)
        mean_n = sum(s[d] * pi[i] for i, s in enumerate(states))
        full = sum(pi[i] for i, s in enumerate(states) if s[d] == k[d])
        lq = sum(max(s[d] - 1, 0) * pi[i] for i, s in enumerate(states))
        idle = sum(pi[i] for i, s in enumerate(states) if s[d] == 0)
        p0_dev.append(idle)

        load = alpha[d] * B
        lam_ref = alpha[d] * full
        a_eff = alpha[d] * (1.0 - full)
        w_d = mean_n / a_eff if a_eff > 0 else float("nan")
        wq_d = lq / a_eff if a_eff > 0 else float("nan")

        load_sys += load
        loss_sys += p[d] * full
        throughput_sys += a_eff
        L_sys += mean_n
        Lq_sys += lq

        res["devices"].append({
            "device": d + 1,
            "load": load,
            "utilization": busy,
            "idle": idle,
            "mean_number": mean_n,
            "mean_queue": lq,
            "loss_prob": full,
            "loss_intensity": lam_ref,
            "throughput": a_eff,
            "wait_time": wq_d,
            "response_time": w_d,
        })

    a_eff_sys = LAM * (1.0 - loss_sys)
    w_sys = L_sys / a_eff_sys if a_eff_sys > 0 else float("nan")
    wq_sys = Lq_sys / a_eff_sys if a_eff_sys > 0 else float("nan")
    p0_sys = sum(pi[i] for i, s in enumerate(states) if s[0] == 0 and s[1] == 0 and s[2] == 0)

    res["system"] = {
        "load": load_sys,
        "utilization_sum": sum(d["utilization"] for d in res["devices"]),
        "utilization_mean": sum(d["utilization"] for d in res["devices"]) / 3.0,
        "idle": p0_sys,
        "mean_number": L_sys,
        "mean_queue": Lq_sys,
        "loss_prob": loss_sys,
        "loss_intensity": LAM * loss_sys,
        "throughput": a_eff_sys,
        "wait_time": wq_sys,
        "response_time": w_sys,
    }
    return res


# ---------------------------------------------------------------------------
# СИСТЕМА_2: 1 прибор, буфер 2, гиперэкспоненциальный H_{1.5} (v = 1.5)
# ---------------------------------------------------------------------------

def hyperexponential_balanced_params(v, mean):
    """
    Параметры двухфазного гиперэкспоненциального закона H2 по гипотезе
    сбалансированных средних q*b1 = (1-q)*b2 = mean / 2.
    """
    v2 = v * v
    q = (1.0 + math.sqrt((v2 - 1.0) / (v2 + 1.0))) / 2.0
    b1 = mean / (2.0 * q)
    b2 = mean / (2.0 * (1.0 - q))
    mu1 = 1.0 / b1
    mu2 = 1.0 / b2
    return q, 1.0 - q, b1, b2, mu1, mu2


def build_system2():
    v = 1.5
    q, p2_prob, b1, b2, mu1, mu2 = hyperexponential_balanced_params(v, B)

    # 7 состояний:
    # 0: (0, None) - система пуста
    # 1: (1, 1)    - 1 заявка, обслуживается в фазе 1
    # 2: (1, 2)    - 1 заявка, обслуживается в фазе 2
    # 3: (2, 1)    - 2 заявки (1 в фазе 1, 1 в очереди)
    # 4: (2, 2)    - 2 заявки (1 в фазе 2, 1 в очереди)
    # 5: (3, 1)    - 3 заявки (1 в фазе 1, 2 в очереди — накопитель заполнен)
    # 6: (3, 2)    - 3 заявки (1 в фазе 2, 2 в очереди — накопитель заполнен)
    states = [
        (0, None),
        (1, 1),
        (1, 2),
        (2, 1),
        (2, 2),
        (3, 1),
        (3, 2),
    ]
    idx = {s: i for i, s in enumerate(states)}
    tr = {}

    def add(i, j, rate):
        tr[(i, j)] = tr.get((i, j), 0.0) + rate

    # Из (0, None):
    add(idx[(0, None)], idx[(1, 1)], LAM * q)
    add(idx[(0, None)], idx[(1, 2)], LAM * p2_prob)

    # Из (1, 1):
    add(idx[(1, 1)], idx[(0, None)], mu1)
    add(idx[(1, 1)], idx[(2, 1)], LAM)

    # Из (1, 2):
    add(idx[(1, 2)], idx[(0, None)], mu2)
    add(idx[(1, 2)], idx[(2, 2)], LAM)

    # Из (2, 1):
    add(idx[(2, 1)], idx[(1, 1)], mu1 * q)
    add(idx[(2, 1)], idx[(1, 2)], mu1 * p2_prob)
    add(idx[(2, 1)], idx[(3, 1)], LAM)

    # Из (2, 2):
    add(idx[(2, 2)], idx[(1, 1)], mu2 * q)
    add(idx[(2, 2)], idx[(1, 2)], mu2 * p2_prob)
    add(idx[(2, 2)], idx[(3, 2)], LAM)

    # Из (3, 1):
    add(idx[(3, 1)], idx[(2, 1)], mu1 * q)
    add(idx[(3, 1)], idx[(2, 2)], mu1 * p2_prob)
    # поступление при n=3 теряется (нет перехода)

    # Из (3, 2):
    add(idx[(3, 2)], idx[(2, 1)], mu2 * q)
    add(idx[(3, 2)], idx[(2, 2)], mu2 * p2_prob)
    # поступление теряется

    return states, tr, (q, p2_prob, b1, b2, mu1, mu2)


def char_system2(pi, states, h_params):
    q, p2_prob, b1, b2, mu1, mu2 = h_params

    # Вероятность простоя
    p0 = pi[0]
    # Загрузка прибора
    busy = sum(pi[1:])
    # Очередь: в состояниях (2, ph) - 1 заявка; в (3, ph) - 2 заявки
    lq = 1.0 * (pi[3] + pi[4]) + 2.0 * (pi[5] + pi[6])
    # Всего заявок в системе
    mean_n = 1.0 * (pi[1] + pi[2]) + 2.0 * (pi[3] + pi[4]) + 3.0 * (pi[5] + pi[6])
    # Вероятность потери: когда система полна (n = 3)
    loss_prob = pi[5] + pi[6]
    # Интенсивности
    load = LAM * B
    lam_ref = LAM * loss_prob
    a_eff = LAM * (1.0 - loss_prob)
    # Времена
    w = mean_n / a_eff if a_eff > 0 else float("nan")
    wq = lq / a_eff if a_eff > 0 else float("nan")

    dev = [{
        "device": 1,
        "load": load,
        "utilization": busy,
        "idle": p0,
        "mean_number": mean_n,
        "mean_queue": lq,
        "loss_prob": loss_prob,
        "loss_intensity": lam_ref,
        "throughput": a_eff,
        "wait_time": wq,
        "response_time": w,
    }]

    return {
        "devices": dev,
        "system": {
            "load": load,
            "utilization_sum": busy,
            "utilization_mean": busy,
            "idle": p0,
            "mean_number": mean_n,
            "mean_queue": lq,
            "loss_prob": loss_prob,
            "loss_intensity": lam_ref,
            "throughput": a_eff,
            "wait_time": wq,
            "response_time": w,
        }
    }


def state_label_s1(s):
    return f"({s[0]},{s[1]},{s[2]})"


def state_label_s2(s):
    if s[1] is None:
        return "(0)"
    return f"({s[0]},Ф{s[1]})"


def export_matrix(path, states, q_mat, label_fn):
    n = len(states)
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"{n}\n")
        for i, s in enumerate(states):
            f.write(f"{i + 1}: {label_fn(s)}\n")
        for i in range(n):
            row_str = " ".join(f"{q_mat[i][j]:12.6f}" for j in range(n))
            f.write(f"{row_str}\n")


def main():
    # 1. Построение СИСТЕМЫ_1
    s1, tr1, alpha1, k1, p1 = build_system1()
    pi1, q1 = stationary(s1, tr1)
    c1 = char_system1(pi1, s1, alpha1, k1, p1)

    # 2. Построение СИСТЕМЫ_2
    s2, tr2, h_params = build_system2()
    pi2, q2 = stationary(s2, tr2)
    c2 = char_system2(pi2, s2, h_params)

    # Каталог для данных
    base_dir = os.path.dirname(os.path.abspath(__file__))
    data_dir = os.path.join(base_dir, "..", "data")
    os.makedirs(data_dir, exist_ok=True)

    # Экспорт матриц
    export_matrix(os.path.join(data_dir, "sistema_1_matrix.txt"), s1, q1, state_label_s1)
    export_matrix(os.path.join(data_dir, "sistema_2_matrix.txt"), s2, q2, state_label_s2)

    # Формирование текстового отчёта
    lines = []
    lines.append("=" * 72)
    lines.append("РЕЗУЛЬТАТЫ РАСЧЕТА МАРКОВСКИХ МОДЕЛЕЙ СМО (УИР 2, вариант 43/2/19)")
    lines.append("=" * 72)
    lines.append("")
    lines.append("ИСХОДНЫЕ ДАННЫЕ:")
    lines.append(f"  Интенсивность входного потока: lambda = {LAM} 1/с")
    lines.append(f"  Средняя длительность обслуживания: b = {B} с")
    lines.append("")
    lines.append("СИСТЕМА_1 (вариант N1 = 43):")
    lines.append("  Число приборов: 3 (экспоненциальные, mu = 1/15 1/с)")
    lines.append("  Емкости накопителей: 0/2/0 (K1=1, K2=3, K3=1)")
    lines.append("  Вероятности направления заявок: p = (0.5, 0.15, 0.35)")
    lines.append(f"  Число состояний: {len(s1)}")
    lines.append("")
    lines.append("СИСТЕМА_2 (вариант N2 = 2):")
    lines.append("  Число приборов: 1")
    lines.append("  Емкость накопителя: 2 (K = 3 заявки максимум)")
    lines.append("  Закон обслуживания: гиперэкспоненциальный H_{1,5} (v = 1.5, b = 15 с)")
    lines.append(f"  Параметры H2: q = {h_params[0]:.6f}, 1-q = {h_params[1]:.6f}")
    lines.append(f"                b1 = {h_params[2]:.4f} с (mu1 = {h_params[4]:.6f} 1/с)")
    lines.append(f"                b2 = {h_params[3]:.4f} с (mu2 = {h_params[5]:.6f} 1/с)")
    lines.append(f"  Число состояний: {len(s2)}")
    lines.append("")
    lines.append("КРИТЕРИЙ ЭФФЕКТИВНОСТИ:")
    lines.append("  (б) — минимальные потери заявок P_loss")
    lines.append("")

    lines.append("-" * 72)
    lines.append("ФОРМА 1. СТАЦИОНАРНЫЕ ВЕРОЯТНОСТИ СОСТОЯНИЙ")
    lines.append("-" * 72)
    lines.append("СИСТЕМА_1:")
    for i, s in enumerate(s1):
        lines.append(f"  E{i+1:2d}: {state_label_s1(s):12s}  pi = {pi1[i]:.6f}")
    lines.append("")
    lines.append("СИСТЕМА_2:")
    for i, s in enumerate(s2):
        lines.append(f"  E{i+1:2d}: {state_label_s2(s):12s}  pi = {pi2[i]:.6f}")
    lines.append("")

    lines.append("-" * 72)
    lines.append("ФОРМА 2. ХАРАКТЕРИСТИКИ СИСТЕМ")
    lines.append("-" * 72)
    lines.append(f"{'Характеристика':<28s} | {'Прибор':<8s} | {'СИСТЕМА_1':<12s} | {'СИСТЕМА_2':<12s}")
    lines.append("-" * 72)

    # Нагрузка
    lines.append(f"{'Нагрузка a':<28s} | {'П1':<8s} | {c1['devices'][0]['load']:<12.4f} | {c2['devices'][0]['load']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['load']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['load']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Сумм.':<8s} | {c1['system']['load']:<12.4f} | {c2['system']['load']:<12.4f}")
    lines.append("-" * 72)

    # Загрузка
    lines.append(f"{'Загрузка rho':<28s} | {'П1':<8s} | {c1['devices'][0]['utilization']:<12.4f} | {c2['devices'][0]['utilization']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['utilization']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['utilization']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Сумм.':<8s} | {c1['system']['utilization_sum']:<12.4f} | {c2['system']['utilization_sum']:<12.4f}")
    lines.append(f"{'':<28s} | {'Средн.':<8s} | {c1['system']['utilization_mean']:<12.4f} | {c2['system']['utilization_mean']:<12.4f}")
    lines.append("-" * 72)

    # Простой
    lines.append(f"{'Коэф. простоя p0':<28s} | {'П1':<8s} | {c1['devices'][0]['idle']:<12.4f} | {c2['devices'][0]['idle']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['idle']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['idle']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Система':<8s} | {c1['system']['idle']:<12.4f} | {c2['system']['idle']:<12.4f}")
    lines.append("-" * 72)

    # Длина очереди
    lines.append(f"{'Длина очереди Lq':<28s} | {'П1':<8s} | {c1['devices'][0]['mean_queue']:<12.4f} | {c2['devices'][0]['mean_queue']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['mean_queue']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['mean_queue']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Сумм.':<8s} | {c1['system']['mean_queue']:<12.4f} | {c2['system']['mean_queue']:<12.4f}")
    lines.append("-" * 72)

    # Число заявок
    lines.append(f"{'Число заявок L':<28s} | {'П1':<8s} | {c1['devices'][0]['mean_number']:<12.4f} | {c2['devices'][0]['mean_number']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['mean_number']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['mean_number']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Сумм.':<8s} | {c1['system']['mean_number']:<12.4f} | {c2['system']['mean_number']:<12.4f}")
    lines.append("-" * 72)

    # Время ожидания
    lines.append(f"{'Время ожидания Wq, с':<28s} | {'П1':<8s} | {c1['devices'][0]['wait_time']:<12.4f} | {c2['devices'][0]['wait_time']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['wait_time']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['wait_time']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Система':<8s} | {c1['system']['wait_time']:<12.4f} | {c2['system']['wait_time']:<12.4f}")
    lines.append("-" * 72)

    # Время пребывания
    lines.append(f"{'Время пребывания W, с':<28s} | {'П1':<8s} | {c1['devices'][0]['response_time']:<12.4f} | {c2['devices'][0]['response_time']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['response_time']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['response_time']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Система':<8s} | {c1['system']['response_time']:<12.4f} | {c2['system']['response_time']:<12.4f}")
    lines.append("-" * 72)

    # Вероятность потери
    lines.append(f"{'Вероятность потери P_loss':<28s} | {'П1':<8s} | {c1['devices'][0]['loss_prob']:<12.4f} | {c2['devices'][0]['loss_prob']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['loss_prob']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['loss_prob']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Система':<8s} | {c1['system']['loss_prob']:<12.4f} | {c2['system']['loss_prob']:<12.4f}")
    lines.append("-" * 72)

    # Производительность
    lines.append(f"{'Производительность A_eff':<28s} | {'П1':<8s} | {c1['devices'][0]['throughput']:<12.4f} | {c2['devices'][0]['throughput']:<12.4f}")
    lines.append(f"{'':<28s} | {'П2':<8s} | {c1['devices'][1]['throughput']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'П3':<8s} | {c1['devices'][2]['throughput']:<12.4f} | {'—':<12s}")
    lines.append(f"{'':<28s} | {'Сумм.':<8s} | {c1['system']['throughput']:<12.4f} | {c2['system']['throughput']:<12.4f}")
    lines.append("-" * 72)

    # Сравнение
    lines.append("")
    lines.append("СРАВНИТЕЛЬНЫЙ АНАЛИЗ ПО КРИТЕРИЮ ЭФФЕКТИВНОСТИ:")
    p_loss_1 = c1['system']['loss_prob']
    p_loss_2 = c2['system']['loss_prob']
    lines.append(f"  Критерий (б) — минимальные потери заявок:")
    lines.append(f"    СИСТЕМА_1: P_loss = {p_loss_1:.4f} ({p_loss_1*100:.2f}%)")
    lines.append(f"    СИСТЕМА_2: P_loss = {p_loss_2:.4f} ({p_loss_2*100:.2f}%)")
    best = "СИСТЕМА_1" if p_loss_1 < p_loss_2 else "СИСТЕМА_2"
    lines.append(f"  ВЫВОД: Наилучшим вариантом является {best} (потери меньше на {abs(p_loss_1 - p_loss_2)*100:.2f}%).")
    lines.append("")
    lines.append(f"  Дополнительно (критерий в — максимальная загрузка):")
    lines.append(f"    СИСТЕМА_1: суммарная загрузка {c1['system']['utilization_sum']:.4f}, средняя {c1['system']['utilization_mean']:.4f}")
    lines.append(f"    СИСТЕМА_2: загрузка прибора {c2['system']['utilization_mean']:.4f}")

    results_text = "\n".join(lines)
    print(results_text)

    with open(os.path.join(data_dir, "results.txt"), "w", encoding="utf-8") as f:
        f.write(results_text)


if __name__ == "__main__":
    main()
