#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Единый скрипт запуска всех экспериментов УИР 3 (часть 1, СМО).
Запускает smo_model.main() и выводит все результаты в консоль.

Запуск:
    cd lab_3
    python3 prog/run_experiments.py
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import smo_model


def main():
    smo_model.main()


if __name__ == "__main__":
    main()
