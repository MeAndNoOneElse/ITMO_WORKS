#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Дискретно-событийное моделирование системы массового обслуживания общего вида G/G/K/E.
Реализация на Python (GPSS World в этой среде недоступен).

Модель:
  - K обслуживающих приборов, общая очередь (накопитель) ёмкостью E (мест в очереди,
    не считая заявок на приборах). E = None -> очередь неограниченной ёмкости.
  - Дисциплина обслуживания FIFO.
  - При прибытии заявки: свободный прибор -> немедленное обслуживание;
    иначе, если есть место в очереди -> в очередь; иначе -> потеря.
  - По завершении обслуживания: если очередь не пуста, следующая заявка берётся из
    очереди (время ожидания = текущее время - время прибытия в очередь).
"""
import heapq
import json
import math
import random
import os

# ---------------------------------------------------------------------------
# Исходные данные (трасса из УИР 1, файл numbers.txt)
# ---------------------------------------------------------------------------
TRACE_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                          os.pardir, "data", "trace_uir1.txt")

with open(TRACE_PATH, "r") as f:
    TRACE_VALUES = [float(line.strip().replace(",", "."))
                    for line in f if line.strip()]

TRACE_MEAN = sum(TRACE_VALUES) / len(TRACE_VALUES)
TRACE_VAR = sum((x - TRACE_MEAN) ** 2 for x in TRACE_VALUES) / len(TRACE_VALUES)
TRACE_STD = math.sqrt(TRACE_VAR)
TRACE_CV = TRACE_STD / TRACE_MEAN
TRACE_LAMBDA = 1.0 / TRACE_MEAN  # интенсивность, соответствующая трассе

# ---------------------------------------------------------------------------
# Генераторы случайных величин
# ---------------------------------------------------------------------------
def exp_sampler(mean, rng):
    """Экспоненциальное распределение со средним mean."""
    return rng.expovariate(1.0 / mean)


def erlang_sampler(k, mean, rng):
    """Эрланг k-го порядка со средним mean (сумма k экспоненциальных со средним mean/k)."""
    return sum(rng.expovariate(k / mean) for _ in range(k))


def hyper2_sampler(mean, cv, rng):
    """
    Двухфазная гиперэкспоненциальная с заданным средним mean и КВ cv (>1).
    Формулы (сбалансированная гиперэкспонента, см. УИР 2):
      q = (1 + sqrt((cv^2-1)/(cv^2+1)))/2
      фаза 1 (вероятность q): экспоненциа со средним mean/(2q)
      фаза 2 (вероятность 1-q): экспоненциа со средним mean/(2(1-q))
    """
    q = (1.0 + math.sqrt((cv * cv - 1.0) / (cv * cv + 1.0))) / 2.0
    m1 = mean / (2.0 * q)
    m2 = mean / (2.0 * (1.0 - q))
    if rng.random() < q:
        return exp_sampler(m1, rng)
    return exp_sampler(m2, rng)


def uniform_sampler(mean, rng):
    """Равномерное на [0, 2*mean] (среднее mean, КВ = 1/sqrt(3))."""
    return rng.random() * 2.0 * mean


class TraceSampler:
    """Заданная трасса из УИР 1 (циклическое чтение values, случайное смещение)."""
    def __init__(self, values, rng):
        self.values = values
        self.idx = rng.randrange(len(values))
        self.rng = rng

    def __call__(self, rng=None):
        v = self.values[self.idx]
        self.idx = (self.idx + 1) % len(self.values)
        return v


# ---------------------------------------------------------------------------
# Симулятор СМО G/G/K/E
# ---------------------------------------------------------------------------
class SMO:
    def __init__(self, interarrival_sampler, service_sampler, K, E, seed):
        self.interarrival_sampler = interarrival_sampler
        self.service_sampler = service_sampler
        self.K = K
        self.E = E  # None -> неограниченная очередь
        self.rng = random.Random(seed)

        self.server_busy_until = [0.0] * K  # время освобождения прибора i
        self.queue = []  # времена прибытия заявок в очередь (FIFO)
        self.events = []  # куча событий (time, type, payload)
        # type: 0 = прибытие, 1 = завершение обслуживания

        self.t = 0.0
        self.t_prev = 0.0
        self.area_queue = 0.0  # интеграл длины очереди по времени
        self.area_busy = [0.0] * K  # интеграл занятости каждого прибора

        self.waits = []       # времена ожидания в очереди
        self.sojourns = []    # времена пребывания в системе
        self.losses = 0
        self.served = 0
        self.arrivals = 0
        self.next_arrival_time = 0.0

    def _schedule(self, time, etype, payload=None):
        heapq.heappush(self.events, (time, etype, payload))

    def _start_service(self, server_idx, arrival_time, t_now):
        service_time = self.service_sampler(self.rng)
        finish = t_now + service_time
        self.server_busy_until[server_idx] = finish
        wait = t_now - arrival_time
        self.waits.append(wait)
        self.sojourns.append(wait + service_time)
        self.served += 1
        self._schedule(finish, 1, server_idx)

    def run(self, n_customers, warmup=0, collect_sample=False):
        # первое прибытие
        self._schedule(self.interarrival_sampler(self.rng), 0, None)
        while self.arrivals < n_customers or self.queue or any(
                self.server_busy_until[i] > self.t for i in range(self.K)):
            if not self.events:
                break
            self.t, etype, payload = heapq.heappop(self.events)
            dt = self.t - self.t_prev
            qlen = len(self.queue)
            self.area_queue += qlen * dt
            for i in range(self.K):
                if self.server_busy_until[i] > self.t_prev:
                    self.area_busy[i] += dt
            self.t_prev = self.t

            if etype == 0:  # прибытие
                self.arrivals += 1
                if self.arrivals <= n_customers:
                    self._schedule(self.t + self.interarrival_sampler(self.rng), 0, None)
                # попытка обслужить
                free = [i for i in range(self.K)
                        if self.server_busy_until[i] <= self.t]
                if free:
                    i = free[0]
                    self._start_service(i, self.t, self.t)
                elif self.E is None or qlen < self.E:
                    self.queue.append(self.t)
                else:
                    self.losses += 1
            else:  # завершение обслуживания
                i = payload
                self.server_busy_until[i] = 0.0
                if self.queue:
                    arrival_time = self.queue.pop(0)
                    self._start_service(i, arrival_time, self.t)

        total_time = self.t
        n_w = len(self.waits)
        res = {
            "K": self.K,
            "E": self.E,
            "customers": n_customers,
            "arrivals": self.arrivals,
            "served": self.served,
            "losses": self.losses,
            "loss_prob": (self.losses / self.arrivals if self.arrivals else 0.0),
            "Wq_mean": (sum(self.waits) / n_w if n_w else 0.0),
            "Wq_std": (math.sqrt(sum((x - sum(self.waits) / n_w) ** 2
                                     for x in self.waits) / n_w) if n_w else 0.0),
            "W_mean": (sum(self.sojourns) / n_w if n_w else 0.0),
            "W_std": (math.sqrt(sum((x - sum(self.sojourns) / n_w) ** 2
                                    for x in self.sojourns) / n_w) if n_w else 0.0),
            "mean_queue_length": (self.area_queue / total_time if total_time else 0.0),
            "server_utilization": [a / total_time for a in self.area_busy],
            "total_sim_time": total_time,
        }
        if collect_sample:
            res["_waits_sample"] = list(self.waits)
        # коэффициенты вариации
        if res["Wq_mean"] > 0:
            res["Wq_cv"] = res["Wq_std"] / res["Wq_mean"]
        if res["W_mean"] > 0:
            res["W_cv"] = res["W_std"] / res["W_mean"]
        return res


def replicate(interarrival_sampler, service_sampler, K, E, n_customers, R, seed0):
    """R независимых репликаций; возвращает среднее и стандартную ошибку."""
    out = []
    for r in range(R):
        res = SMO(interarrival_sampler, service_sampler, K, E, seed0 + 1000 * r + 1).run(n_customers)
        out.append(res)
    keys = ["loss_prob", "Wq_mean", "Wq_cv", "W_mean", "W_cv", "mean_queue_length"]
    agg = {}
    for k in keys:
        vals = [x[k] for x in out]
        m = sum(vals) / len(vals)
        sd = math.sqrt(sum((x - m) ** 2 for x in vals) / (len(vals) - 1)) if len(vals) > 1 else 0.0
        se = sd / math.sqrt(len(vals)) if len(vals) > 1 else 0.0
        agg[k] = {"mean": m, "std": sd, "se": se,
                  "ci_lo": m - 3.182 * se, "ci_hi": m + 3.182 * se}  # t(0.975, df=3)
    agg["replications"] = out
    return agg


# ---------------------------------------------------------------------------
# Аналітические формулы (М/М/1 и M/G/1)
# ---------------------------------------------------------------------------
def mm1(lam, b):
    rho = lam * b
    Wq = rho * b / (1 - rho) if rho < 1 else float("inf")
    W = b / (1 - rho) if rho < 1 else float("inf")
    return {"rho": rho, "Wq": Wq, "W": W, "P_loss": 0.0}


def mg1(lam, b, cv_s):
    """Формула Поляцzka-Хинчина для M/G/1."""
    rho = lam * b
    Es2 = b * b * (1.0 + cv_s * cv_s)  # второй момент обслуживания
    Wq = lam * Es2 / (2.0 * (1 - rho)) if rho < 1 else float("inf")
    W = Wq + b
    return {"rho": rho, "Wq": Wq, "W": W, "P_loss": 0.0}


# ---------------------------------------------------------------------------
# Эксперименты части 1
# ---------------------------------------------------------------------------
# Базовые параметры (из УИР 1 трасса + УИР 2 начальные установки):
MEAN_INTERARRIVAL = TRACE_MEAN      # 0.9449 с (среднее по трассе УИР 1)
CV_INTERARRIVAL_TRACE = TRACE_CV    # 1.5328
LAMBDA_TRACE = TRACE_LAMBDA           # 1.0583 с^-1
B_SERVICE = 15.0                      # среднее обслуживание, с (из УИР 2)
R_REPL = 4                            # число репликаций
N_CUSTOMERS = 10000                   # заявок на репликацию


def service_sampler_for(kind, mean, rng):
    if kind == "exp":
        return lambda rr: exp_sampler(mean, rr)
    if kind == "erlang2":
        return lambda rr: erlang_sampler(2, mean, rr)
    if kind == "hyper2_cv2":
        return lambda rr: hyper2_sampler(mean, 2.0, rr)
    raise ValueError(kind)


def interarrival_sampler_for(kind, mean, rng):
    if kind == "trace":
        ts = TraceSampler(TRACE_VALUES, rng)
        return lambda rr: ts(rr)
    if kind == "approx":  # гиперэкспоненциальная аппроксимация трассы (то же среднее и КВ)
        return lambda rr: hyper2_sampler(mean, CV_INTERARRIVAL_TRACE, rr)
    if kind == "poisson":  # простейший поток
        return lambda rr: exp_sampler(mean, rng)
    if kind == "uniform":
        return lambda rr: uniform_sampler(mean, rng)
    raise ValueError(kind)


def run_transient():
    """Зависимость характеристик от загрузки 0.1..0.9, K=1, простейший поток."""
    results = []
    for rho in [0.1, 0.3, 0.5, 0.7, 0.9]:
        b = rho / LAMBDA_TRACE  # среднее обслуживание для загрузки rho при K=1
        agg = replicate(lambda rr: exp_sampler(MEAN_INTERARRIVAL, rr),
                        lambda rr: exp_sampler(b, rr),
                        K=1, E=None, n_customers=N_CUSTOMERS, R=R_REPL, seed0=1000)
        ana = mm1(LAMBDA_TRACE, b)
        results.append({"rho": rho, "b": b,
                        "sim": agg["Wq_mean"], "sim_ci": (agg["Wq_mean"]["ci_lo"], agg["Wq_mean"]["ci_hi"]),
                        "sim_loss": agg["loss_prob"],
                        "ana_Wq": ana["Wq"], "ana_W": ana["W"]})
    return results


def run_transient_duration():
    """Число заявок до установления стационарного режима ( отклонение скользящего
    среднего Wq от最終ного значения < 5% ). K=1, простейший поток, E=None."""
    results = []
    n_total = 20000
    block = 2000
    for rho in [0.1, 0.3, 0.5, 0.7, 0.9]:
        b = rho / LAMBDA_TRACE
        res = SMO(lambda rr: exp_sampler(MEAN_INTERARRIVAL, rr),
                  lambda rr: exp_sampler(b, rr),
                  K=1, E=None, seed=7777).run(n_total)
        waits = res["_waits_sample"] if "_waits_sample" in res else []
        # если выборки нет, запустим ещё раз с collect_sample
        if not waits:
            res = SMO(lambda rr: exp_sampler(MEAN_INTERARRIVAL, rr),
                      lambda rr: exp_sampler(b, rr),
                      K=1, E=None, seed=7777).run(n_total, collect_sample=True)
            waits = res["_waits_sample"]
        # скользящее среднее по блокам
        n_blocks = len(waits) // block
        block_means = [sum(waits[i*block:(i+1)*block]) / block for i in range(n_blocks)]
        final_mean = sum(block_means[-5:]) / 5  # среднее по последним 5 блокам
        stable_block = n_blocks
        for i in range(n_blocks):
            if abs(block_means[i] - final_mean) / final_mean < 0.05:
                # проверим, что остальные тоже稳定
                if all(abs(block_means[j] - final_mean) / final_mean < 0.05 for j in range(i, min(i+3, n_blocks))):
                    stable_block = i
                    break
        customers_to_stationary = (stable_block + 1) * block
        results.append({"rho": rho, "b": b,
                        "customers_to_stationary": customers_to_stationary,
                        "final_Wq": final_mean})
    return results


def run_flows():
    """Виды потока при загрузках 0.5, 0.75, 0.95, 0.99, K=1, E=None."""
    flows = ["trace", "approx", "poisson", "uniform"]
    rhos = [0.5, 0.75, 0.95, 0.99]
    out = []
    for rho in rhos:
        b = rho / LAMBDA_TRACE
        row = {"rho": rho, "b": b}
        for kind in flows:
            agg = replicate(lambda rr, k=kind: interarrival_sampler_for(k, MEAN_INTERARRIVAL, rr)(rr),
                            lambda rr: exp_sampler(b, rr),
                            K=1, E=None, n_customers=N_CUSTOMERS, R=R_REPL, seed0=2000)
            row[kind] = {
                "Wq_mean": agg["Wq_mean"]["mean"], "Wq_ci": (agg["Wq_mean"]["ci_lo"], agg["Wq_mean"]["ci_hi"]),
                "W_mean": agg["W_mean"]["mean"], "W_ci": (agg["W_mean"]["ci_lo"], agg["W_mean"]["ci_hi"]),
                "P_loss": agg["loss_prob"]["mean"],
                "Wq_cv": agg["Wq_cv"]["mean"], "W_cv": agg["W_cv"]["mean"],
            }
        out.append(row)
    return out


def run_service_laws():
    """Законы обслуживания: экспоненциальный, Эрланг 2, гиперэкспоненциальная (КВ=2)."""
    kinds = ["exp", "erlang2", "hyper2_cv2"]
    rho = 0.75
    b = rho / LAMBDA_TRACE
    cv_map = {"exp": 1.0, "erlang2": 1.0 / math.sqrt(2.0), "hyper2_cv2": 2.0}
    out = []
    for kind in kinds:
        agg = replicate(lambda rr: exp_sampler(MEAN_INTERARRIVAL, rr),
                        lambda rr, k=kind: service_sampler_for(k, b, rr)(rr),
                        K=1, E=None, n_customers=N_CUSTOMERS, R=R_REPL, seed0=3000)
        ana = mg1(LAMBDA_TRACE, b, cv_map[kind])
        out.append({"kind": kind, "b": b, "cv_s": cv_map[kind],
                    "sim_Wq": agg["Wq_mean"]["mean"], "sim_Wq_ci": (agg["Wq_mean"]["ci_lo"], agg["Wq_mean"]["ci_hi"]),
                    "sim_W": agg["W_mean"]["mean"], "sim_W_ci": (agg["W_mean"]["ci_lo"], agg["W_mean"]["ci_hi"]),
                    "sim_P_loss": agg["loss_prob"]["mean"],
                    "sim_Wq_cv": agg["Wq_cv"]["mean"], "sim_W_cv": agg["W_cv"]["mean"],
                    "ana_Wq": ana["Wq"], "ana_W": ana["W"]})
    return out


def run_capacity():
    """Влияние ёмкости накопителя E при загрузке 0.5 и 0.9, K=1, простейший поток."""
    Es = [1, 2, 3, 5, 10, 20, 50, 100]
    rhos = [0.5, 0.9]
    out = []
    for rho in rhos:
        b = rho / LAMBDA_TRACE
        row = {"rho": rho, "b": b, "E": []}
        for E in Es:
            agg = replicate(lambda rr: exp_sampler(MEAN_INTERARRIVAL, rr),
                            lambda rr: exp_sampler(b, rr),
                            K=1, E=E, n_customers=N_CUSTOMERS, R=R_REPL, seed0=4000)
            row["E"].append({"E": E,
                             "P_loss": agg["loss_prob"]["mean"],
                             "P_loss_ci": (agg["loss_prob"]["ci_lo"], agg["loss_prob"]["ci_hi"]),
                             "Wq_mean": agg["Wq_mean"]["mean"],
                             "W_mean": agg["W_mean"]["mean"]})
        out.append(row)
    return out


def run_servers():
    """Число приборов K = 1, 2, 3 при постоянной загрузке, простейший поток."""
    rhos = [0.5, 0.75, 0.9, 0.95]
    Ks = [1, 2, 3]
    out = []
    for rho in rhos:
        b_total = rho / LAMBDA_TRACE  # суммарное среднее обслуживание на все приборы
        row = {"rho": rho, "K": []}
        for K in Ks:
            b = b_total / K  # среднее обслуживание на прибор, суммарная загрузка rho
            agg = replicate(lambda rr: exp_sampler(MEAN_INTERARRIVAL, rr),
                            lambda rr: exp_sampler(b, rr),
                            K=K, E=None, n_customers=N_CUSTOMERS, R=R_REPL, seed0=5000)
            row["K"].append({"K": K, "b_per_server": b,
                             "Wq_mean": agg["Wq_mean"]["mean"],
                             "Wq_ci": (agg["Wq_mean"]["ci_lo"], agg["Wq_mean"]["ci_hi"]),
                             "W_mean": agg["W_mean"]["mean"],
                             "P_loss": agg["loss_prob"]["mean"]})
        out.append(row)
    return out


def main():
    os.makedirs(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                             os.pardir, "data"), exist_ok=True)
    data_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                            os.pardir, "data")

    print("=== Трасса УИР 1: n=%d, mean=%.4f с, std=%.4f, CV=%.4f, lambda=%.4f с^-1 ==="
          % (len(TRACE_VALUES), TRACE_MEAN, TRACE_STD, TRACE_CV, TRACE_LAMBDA))

    all_results = {}

    print("\n--- Эксперимент 2.2.2: загрузка 0.1..0.9, K=1, простейший поток ---")
    r = run_transient()
    all_results["transient"] = r
    for row in r:
        print("rho=%.2f b=%.4f sim Wq=%.4f (CI [%.4f, %.4f]) ana Wq=%.4f"
              % (row["rho"], row["b"], row["sim"]["mean"], row["sim_ci"][0],
                 row["sim_ci"][1], row["ana_Wq"]))

    print("\n--- Эксперимент 2.2.2д: длительность переходного режима (число заявок до стационара) ---")
    r_dur = run_transient_duration()
    all_results["transient_duration"] = r_dur
    for row in r_dur:
        print("rho=%.2f b=%.4f заявки_до_стационара=%d Wq_оконч=%.4f"
              % (row["rho"], row["b"], row["customers_to_stationary"], row["final_Wq"]))

    print("\n--- Эксперимент 2.2.3: виды потока при rho=0.5,0.75,0.95,0.99 ---")
    r = run_flows()
    all_results["flows"] = r
    for row in r:
        print("rho=%.2f b=%.4f" % (row["rho"], row["b"]))
        for k in ["trace", "approx", "poisson", "uniform"]:
            v = row[k]
            print("   %-9s Wq=%.4f W=%.4f Ploss=%.5f CV(Wq)=%.3f CV(W)=%.3f"
                  % (k, v["Wq_mean"], v["W_mean"], v["P_loss"], v["Wq_cv"], v["W_cv"]))

    print("\n--- Эксперимент 2.2.4: законы обслуживания, rho=0.75 ---")
    r = run_service_laws()
    all_results["service_laws"] = r
    for row in r:
        print("  %-11s cv_s=%.3f sim Wq=%.4f (CI [%.4f,%.4f]) ana M/G/1 Wq=%.4f"
              % (row["kind"], row["cv_s"], row["sim_Wq"], row["sim_Wq_ci"][0],
                 row["sim_Wq_ci"][1], row["ana_Wq"]))

    print("\n--- Эксперимент 2.2.5: ёмкость накопителя ---")
    r = run_capacity()
    all_results["capacity"] = r
    for row in r:
        print("  rho=%.2f b=%.4f" % (row["rho"], row["b"]))
        for e in row["E"]:
            print("     E=%-4d P_loss=%.5f Wq=%.4f W=%.4f"
                  % (e["E"], e["P_loss"], e["Wq_mean"], e["W_mean"]))

    print("\n--- Эксперимент 2.2.6: число приборов K=1,2,3 при постоянной загрузке ---")
    r = run_servers()
    all_results["servers"] = r
    for row in r:
        print("  rho=%.2f" % row["rho"])
        for k in row["K"]:
            print("     K=%d b=%.4f Wq=%.4f W=%.4f Ploss=%.5f"
                  % (k["K"], k["b_per_server"], k["Wq_mean"], k["W_mean"], k["P_loss"]))

    with open(os.path.join(data_dir, "results.json"), "w") as f:
        json.dump(all_results, f, ensure_ascii=False, indent=1, default=float)

    # Также сохраним плоские CSV для ключевых таблиц
    with open(os.path.join(data_dir, "transient.csv"), "w", newline="") as f:
        import csv
        w = csv.writer(f)
        w.writerow(["rho", "b", "sim_Wq_mean", "sim_Wq_ci_lo", "sim_Wq_ci_hi",
                    "ana_Wq_MM1", "sim_P_loss"])
        for row in all_results["transient"]:
            w.writerow([row["rho"], row["b"], row["sim"]["mean"], row["sim_ci"][0],
                        row["sim_ci"][1], row["ana_Wq"], row["sim_loss"]])

    print("\nРезультаты сохранены в data/results.json и data/transient.csv")


if __name__ == "__main__":
    main()
