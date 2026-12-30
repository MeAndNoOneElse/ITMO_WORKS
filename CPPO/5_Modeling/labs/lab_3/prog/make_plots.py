#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Построение графиков для отчёта УИР 3, часть 1 (из data/results.json в graphics/).
Все рисунки строятся из фактических данных имитационного моделирования (реализация на Python)."""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFont

import smo_model as m

BASE = os.path.dirname(os.path.abspath(__file__))
DATA_DIR = os.path.join(BASE, os.pardir, "data")
GRAPH_DIR = os.path.join(BASE, os.pardir, "graphics")
os.makedirs(GRAPH_DIR, exist_ok=True)

FONT_PATH = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
def font(size):
    try:
        return ImageFont.truetype(FONT_PATH, size)
    except Exception:
        return ImageFont.load_default()

COLORS = {
    "trace": (31, 119, 180), "approx": (255, 127, 14), "poisson": (44, 160, 44),
    "uniform": (214, 39, 40), "sim": (31, 119, 180), "ana": (214, 39, 40),
}

def new_canvas(w, h):
    return Image.new("RGB", (w, h), "white"), ImageDraw.Draw(Image.new("RGB", (w, h), "white"))

def save(img, name):
    path = os.path.join(GRAPH_DIR, name)
    img.save(path, "PNG")
    print("saved", path)

def text(d, x, y, s, f, fill=(0, 0, 0), anchor="la"):
    d.text((x, y), s, font=f, fill=fill, anchor=anchor)

def num(v, dec=2):
    return ("%." + str(dec) + "f") % v

# ---------------------------------------------------------------------------
# Линейный график
# series: список (name, [(x,y), ...], color)
# x_tick_labels: опциональные подписи по X (список строк той же длины, что x_ticks)
# ---------------------------------------------------------------------------
def line_chart(title, x_label, y_label, series, x_ticks, out_name,
               x_min=None, x_max=None, y_min=None, y_max=None, log_y=False,
               x_tick_labels=None, width=760, height=520):
    img = Image.new("RGB", (width, height), "white")
    d = ImageDraw.Draw(img)
    f_title = font(18); f_ax = font(13); f_tick = font(11); f_leg = font(11)
    text(d, width / 2, 24, title, f_title, anchor="ma")
    left, right, top, bottom = 130, width - 90, 90, height - 70

    xs = [p[0] for s in series for p in s[1]]
    ys = [p[1] for s in series for p in s[1] if p[1] == p[1] and abs(p[1]) != float("inf")]
    if x_min is None: x_min = min(xs)
    if x_max is None: x_max = max(xs)
    if y_min is None: y_min = min(ys)
    if y_max is None: y_max = max(ys)
    y_pad = (y_max - y_min) * 0.08 if y_max > y_min else 1
    y_min -= y_pad; y_max += y_pad

    def px(x):
        return left + (x - x_min) / (x_max - x_min) * (right - left)
    def py(y):
        if log_y:
            ly = math.log10(max(y, 1e-9)); lymin = math.log10(max(y_min, 1e-9)); lymax = math.log10(max(y_max, 1e-9))
            return bottom - (ly - lymin) / (lymax - lymin) * (bottom - top)
        return bottom - (y - y_min) / (y_max - y_min) * (bottom - top)

    d.line([(left, bottom), (right, bottom)], fill=(0, 0, 0), width=1)
    d.line([(left, bottom), (left, top)], fill=(0, 0, 0), width=1)
    for i, xt in enumerate(x_ticks):
        if x_min <= xt <= x_max:
            xp = px(xt)
            d.line([(xp, bottom), (xp, bottom - 6)], fill=(0, 0, 0), width=1)
            label = x_tick_labels[i] if x_tick_labels else num(xt)
            text(d, xp, bottom + 12, label, f_tick, anchor="ma")
    text(d, left - 15, bottom, num(y_min), f_tick, anchor="ra")
    text(d, left - 15, top, num(y_max), f_tick, anchor="ra")
    text(d, (left + right) / 2, height - 36, x_label, f_ax, anchor="ma")
    d.text((55, (top + bottom) / 2), y_label, font=f_ax, fill=(0, 0, 0),
           anchor="mm", rotation=90)

    for name, pts, color in series:
        screen = [(px(x), py(y)) for (x, y) in pts
                  if y == y and abs(y) != float("inf") and x_min <= x <= x_max]
        for i in range(len(screen) - 1):
            d.line([screen[i], screen[i + 1]], fill=color, width=2)
        for (xp, yp) in screen:
            d.ellipse([xp - 3, yp - 3, xp + 3, yp + 3], fill=color)

    lx = right - 5
    ly = top + 10
    for name, pts, color in series:
        text(d, lx, ly, name, f_leg, fill=color, anchor="ra")
        ly += 18

    save(img, out_name)
    return img

# ---------------------------------------------------------------------------
# Гистограмма
# ---------------------------------------------------------------------------
def histogram(values, out_name, title, x_label, y_label, width=760, height=520):
    img = Image.new("RGB", (width, height), "white")
    d = ImageDraw.Draw(img)
    f_title = font(18); f_ax = font(13); f_tick = font(11)
    text(d, width / 2, 24, title, f_title, anchor="ma")
    left, right, top, bottom = 130, width - 90, 90, height - 70
    vals = [v for v in values if v == v and abs(v) != float("inf")]
    n_bins = 20
    lo, hi = min(vals), max(vals)
    step = (hi - lo) / n_bins
    counts = [0] * n_bins
    for v in vals:
        bi = min(n_bins - 1, int((v - lo) / step))
        counts[bi] += 1
    maxc = max(counts)
    d.line([(left, bottom), (right, bottom)], fill=(0, 0, 0), width=1)
    d.line([(left, bottom), (left, top)], fill=(0, 0, 0), width=1)
    bw = (right - left) / n_bins
    for i, c in enumerate(counts):
        x0 = left + i * bw
        x1 = x0 + bw - 1
        y1 = bottom - c / maxc * (bottom - top)
        d.rectangle([x0, y1, x1, bottom], fill=(31, 119, 180), outline=(255, 255, 255))
    for i in range(0, n_bins, 3):
        xp = left + (i + 0.5) * bw
        d.line([(xp, bottom), (xp, bottom + 6)], fill=(0, 0, 0), width=1)
        text(d, xp, bottom + 12, num(lo + (i + 0.5) * step, 1), f_tick, anchor="ma")
    text(d, left - 15, bottom, "0", f_tick, anchor="ra")
    text(d, left - 15, top, str(maxc), f_tick, anchor="ra")
    text(d, (left + right) / 2, height - 36, x_label, f_ax, anchor="ma")
    d.text((55, (top + bottom) / 2), y_label, font=f_ax, fill=(0, 0, 0),
           anchor="mm", rotation=90)
    save(img, out_name)
    return img

# ---------------------------------------------------------------------------
# Данные
# ---------------------------------------------------------------------------
with open(os.path.join(DATA_DIR, "results.json")) as f:
    R = json.load(f)

# 1. Переходный процесс vs загрузка (2.2.2)
trans = R["transient"]
xs = [t["rho"] for t in trans]
line_chart(
    "Зависимость среднего времени ожидания от загрузки (K=1, простейший поток)",
    "Загрузка \u03c1", "Среднее время ожидания Wq, с",
    [("моделирование", [(t["rho"], t["sim"]["mean"]) for t in trans], COLORS["sim"]),
     ("М/М/1 (аналитика)", [(t["rho"], t["ana_Wq"]) for t in trans], COLORS["ana"])],
    [0.1, 0.3, 0.5, 0.7, 0.9], "fig_transient.png",
    x_min=0.0, x_max=1.0, y_min=0)

# 2. Виды потока (2.2.3)
flows = R["flows"]
line_chart(
    "Влияние вида входного потока на среднее время ожидания",
    "Загрузка \u03c1", "Среднее время ожидания Wq, с",
    [("трасса (УИР 1)", [(f["rho"], f["trace"]["Wq_mean"]) for f in flows], COLORS["trace"]),
     ("аппроксимация", [(f["rho"], f["approx"]["Wq_mean"]) for f in flows], COLORS["approx"]),
     ("простейший", [(f["rho"], f["poisson"]["Wq_mean"]) for f in flows], COLORS["poisson"]),
     ("равномерный", [(f["rho"], f["uniform"]["Wq_mean"]) for f in flows], COLORS["uniform"])],
    [0.5, 0.75, 0.95, 0.99], "fig_flows.png",
    x_min=0.4, x_max=1.0, y_min=0)

# 3. Законы обслуживания (2.2.4)
svc = R["service_laws"]
line_chart(
    "Влияние закона обслуживания на среднее время ожидания (\u03c1=0.75)",
    "Закон обслуживания", "Среднее время ожидания Wq, с",
    [("моделирование", [(i, s["sim_Wq"]) for i, s in enumerate(svc)], COLORS["sim"]),
     ("M/G/1 аналитика", [(i, s["ana_Wq"]) for i, s in enumerate(svc)], COLORS["ana"])],
    [0, 1, 2], "fig_service.png",
    x_min=-0.5, x_max=2.5, y_min=0,
    x_tick_labels=["экспоненц.", "Эрланг 2-го порядка", "гиперэкспоненц.\n(КВ=2)"])

# 4. Ёмкость накопителя (2.2.5)
cap = R["capacity"]
es = [e["E"] for e in cap[0]["E"]]
line_chart(
    "Влияние ёмкости накопителя на вероятность потери",
    "Ёмкость накопителя E", "Вероятность потери",
    [("\u03c1=0.5", [(e["E"], e["P_loss"]) for e in cap[0]["E"]], COLORS["sim"]),
     ("\u03c1=0.9", [(e["E"], e["P_loss"]) for e in cap[1]["E"]], COLORS["uniform"])],
    es, "fig_capacity_loss.png",
    x_min=0, x_max=110, y_min=1e-5, y_max=1, log_y=True)
line_chart(
    "Влияние ёмкости накопителя на среднее время ожидания",
    "Ёмкость накопителя E", "Среднее время ожидания Wq, с",
    [("\u03c1=0.5", [(e["E"], e["Wq_mean"]) for e in cap[0]["E"]], COLORS["sim"]),
     ("\u03c1=0.9", [(e["E"], e["Wq_mean"]) for e in cap[1]["E"]], COLORS["uniform"])],
    es, "fig_capacity_wq.png",
    x_min=0, x_max=110, y_min=0)

# 5. Число приборов (2.2.6)
srv = R["servers"]
ks = [1, 2, 3]
def srv_y(rho, k):
    row = [r for r in srv if r["rho"] == rho][0]
    return row["K"][k - 1]["Wq_mean"]
line_chart(
    "Влияние числа приборов на среднее время ожидания (постоянная загрузка)",
    "Число приборов K", "Среднее время ожидания Wq, с",
    [("\u03c1=0.5", [(k, srv_y(0.5, k)) for k in ks], COLORS["sim"]),
     ("\u03c1=0.75", [(k, srv_y(0.75, k)) for k in ks], COLORS["approx"]),
     ("\u03c1=0.9", [(k, srv_y(0.9, k)) for k in ks], COLORS["poisson"]),
     ("\u03c1=0.95", [(k, srv_y(0.95, k)) for k in ks], COLORS["uniform"])],
    ks, "fig_servers.png",
    x_min=0.5, x_max=3.5, y_min=0)

# 6. Гистограмма времени ожидания (3.5)
one = m.SMO(lambda rr: m.exp_sampler(m.MEAN_INTERARRIVAL, rr),
            lambda rr: m.exp_sampler(0.75 / m.TRACE_LAMBDA, rr),
            K=1, E=None, seed=42).run(40000, collect_sample=True)
histogram(one["_waits_sample"], "fig_hist_waits.png",
          "Гистограмма времени ожидания заявок (\u03c1=0.75, простейший поток, K=1)",
          "Время ожидания Wq, с", "Число заявок")
print("Все графики построены.")
