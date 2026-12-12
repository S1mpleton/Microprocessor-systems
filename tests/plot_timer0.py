"""Render captured Timer0 edges as digital oscilloscope traces."""
import json
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


def draw_panel(ax, data, title, register):
    cycles_per_ms = data["clockHz"] / 1000
    traces = data["traces"]
    longest_period = max(trace["period"] for trace in traces.values())
    right_ms = 2.15 * longest_period / cycles_per_ms
    labels = []

    for offset, value, color in [(1.65, "32", "#17658e"), (0, "192", "#b04331")]:
        trace = traces[value]
        edges = trace["edges"][1:]
        first_rise = next(i for i, (_, level) in enumerate(edges) if level)
        edges = edges[first_rise:]
        start = edges[0][0]
        next_rise = next(cycle for cycle, level in edges[1:] if level)
        period_ms = (next_rise - start) / cycles_per_ms
        x = [(cycle - start) / cycles_per_ms for cycle, _ in edges]
        y = [offset + level for _, level in edges]
        ax.step(x, y, where="post", linewidth=1.5, color=color)
        labels.append(f"{register} = {value}   T = {period_ms:.3f} мс")

    ax.set_title(f"{title} · PB{data['pin']} · делитель {data['divider']}", loc="left")
    ax.set_xlim(0, right_ms)
    ax.set_ylim(-0.22, 3.0)
    ax.set_yticks([0.5, 2.15], labels[::-1], fontsize=9)
    ax.set_xlabel("Время, мс")
    ax.grid(axis="x", color="#dce4ec", linewidth=0.8)
    ax.spines[["top", "right", "left"]].set_visible(False)
    ax.spines["bottom"].set_color("#a1afbd")
    ax.tick_params(axis="y", length=0)


def main(trace_dir, output):
    modes = [
        ("fast", "1. Fast PWM", "OCR0"),
        ("phase", "2. Phase Correct PWM", "OCR0"),
        ("normal", "3. PWM в Normal", "Заполнение"),
        ("ctc", "4. Меандр CTC", "OCR0"),
    ]
    figure, axes = plt.subplots(2, 2, figsize=(13.2, 6.6), layout="constrained")
    first = json.loads((trace_dir / "fast.json").read_text())
    frequency_mhz = first["clockHz"] / 1_000_000
    figure.suptitle(
        f"Лабораторная №8 · Timer0 ATmega32A\n"
        f"Цифровые осциллограммы из AVR8js · команда {first['team']} · {frequency_mhz:g} МГц",
        fontsize=14,
    )
    for ax, (mode, title, register) in zip(axes.flat, modes, strict=True):
        data = json.loads((trace_dir / f"{mode}.json").read_text())
        draw_panel(ax, data, title, register)
    figure.savefig(output, dpi=145)


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
