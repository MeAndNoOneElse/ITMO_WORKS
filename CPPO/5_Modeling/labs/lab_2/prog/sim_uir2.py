#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Дискретно-событийное имитационное моделирование (Монте-Карло) для
проверки аналитических результатов model_uir2.py (УИР 2, вариант 43/2/19).

СИСТЕМА_1: 3 прибора, Exp(mu), буферы 0/2/0, p = (0.5, 0.15, 0.35).
СИСТЕМА_2: 1 прибор, буфер 2, гиперэкспоненциальный H_{1,5} (v = 1.5, b = 15 с).
"""

import math
import random

LAM = 0.4
B = 15.0
MU = 1.0 / B
T_END = 200000.0
SEED = 20261026

# Параметры H2 для СИСТЕМЫ_2
V = 1.5
V2 = V * V
Q_H = (1.0 + math.sqrt((V2 - 1.0) / (V2 + 1.0))) / 2.0
B1_H = B / (2.0 * Q_H)
B2_H = B / (2.0 * (1.0 - Q_H))
MU1_H = 1.0 / B1_H
MU2_H = 1.0 / B2_H


def sample_h2():
    if random.random() < Q_H:
        return random.expovariate(MU1_H)
    else:
        return random.expovariate(MU2_H)


def simulate_system1(t_end=T_END):
    random.seed(SEED)
    k = (1, 3, 1)
    p = (0.5, 0.15, 0.35)

    n = [0, 0, 0]
    t = 0.0
    last_t = 0.0

    time_in_state = [0.0] * 3  # time device is busy
    time_queue = [0.0] * 3
    time_num = [0.0] * 3

    arrivals = [0, 0, 0]
    losses = [0, 0, 0]
    served = [0, 0, 0]

    # Events: list of (time, event_type, device_id)
    # type 0: arrival to system; type 1: departure from device d
    events = [(random.expovariate(LAM), 0, None)]
    next_dep = [None, None, None]

    while events and t < t_end:
        events.sort(key=lambda x: x[0])
        ev_t, ev_type, ev_dev = events.pop(0)
        dt = ev_t - t
        t = ev_t

        for d in range(3):
            if n[d] > 0:
                time_in_state[d] += dt
            time_queue[d] += max(n[d] - 1, 0) * dt
            time_num[d] += n[d] * dt

        if ev_type == 0:
            # arrival
            r = random.random()
            if r < p[0]:
                d = 0
            elif r < p[0] + p[1]:
                d = 1
            else:
                d = 2

            arrivals[d] += 1
            if n[d] < k[d]:
                n[d] += 1
                if n[d] == 1:
                    # device was idle, schedule departure
                    dep_t = t + random.expovariate(MU)
                    events.append((dep_t, 1, d))
            else:
                losses[d] += 1

            # schedule next arrival
            events.append((t + random.expovariate(LAM), 0, None))

        elif ev_type == 1:
            # departure from device ev_dev
            d = ev_dev
            served[d] += 1
            n[d] -= 1
            if n[d] > 0:
                # next customer in queue begins service
                dep_t = t + random.expovariate(MU)
                events.append((dep_t, 1, d))

    total_arr = sum(arrivals)
    total_loss = sum(losses)
    p_loss = total_loss / total_arr if total_arr > 0 else 0.0
    a_eff = sum(served) / t
    rho_dev = [time_in_state[d] / t for d in range(3)]
    lq_dev = [time_queue[d] / t for d in range(3)]
    l_dev = [time_num[d] / t for d in range(3)]

    return {
        "P_loss": p_loss,
        "A_eff": a_eff,
        "rho_dev": rho_dev,
        "rho_mean": sum(rho_dev) / 3.0,
        "Lq": sum(lq_dev),
        "L": sum(l_dev),
        "W": sum(l_dev) / a_eff if a_eff > 0 else 0.0,
    }


def simulate_system2(t_end=T_END):
    random.seed(SEED + 1)
    k = 3  # 1 in server + 2 in buffer
    n = 0
    t = 0.0

    busy_time = 0.0
    queue_time = 0.0
    num_time = 0.0

    arrivals = 0
    losses = 0
    served = 0

    events = [(random.expovariate(LAM), 0)]

    while events and t < t_end:
        events.sort(key=lambda x: x[0])
        ev_t, ev_type = events.pop(0)
        dt = ev_t - t
        t = ev_t

        if n > 0:
            busy_time += dt
        queue_time += max(n - 1, 0) * dt
        num_time += n * dt

        if ev_type == 0:
            # arrival
            arrivals += 1
            if n < k:
                n += 1
                if n == 1:
                    dep_t = t + sample_h2()
                    events.append((dep_t, 1))
            else:
                losses += 1

            events.append((t + random.expovariate(LAM), 0))

        elif ev_type == 1:
            # departure
            served += 1
            n -= 1
            if n > 0:
                dep_t = t + sample_h2()
                events.append((dep_t, 1))

    p_loss = losses / arrivals if arrivals > 0 else 0.0
    a_eff = served / t
    rho = busy_time / t
    lq = queue_time / t
    l = num_time / t

    return {
        "P_loss": p_loss,
        "A_eff": a_eff,
        "rho": rho,
        "Lq": lq,
        "L": l,
        "W": l / a_eff if a_eff > 0 else 0.0,
    }


if __name__ == "__main__":
    print("Запуск имитационного моделирования (Монте-Карло, T = 200000 c)...")
    res1 = simulate_system1()
    print("СИСТЕМА_1:")
    print(f"  P_loss = {res1['P_loss']:.4f}, A_eff = {res1['A_eff']:.4f}, rho_mean = {res1['rho_mean']:.4f}, L = {res1['L']:.4f}, W = {res1['W']:.2f} c")

    res2 = simulate_system2()
    print("СИСТЕМА_2:")
    print(f"  P_loss = {res2['P_loss']:.4f}, A_eff = {res2['A_eff']:.4f}, rho = {res2['rho']:.4f}, L = {res2['L']:.4f}, W = {res2['W']:.2f} c")
