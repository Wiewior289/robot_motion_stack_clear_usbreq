#!/usr/bin/env python3
"""IMU event candidate analyzer for Android CSV logs.

Detects candidate motion events from acceleration residual relative to the
session's robust median vector. This is a diagnostic parser, not a classifier.
Dependencies: pandas, numpy, matplotlib.
"""
from __future__ import annotations
import argparse, json
from pathlib import Path
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt

ACC_TYPE = 35
GYRO_TYPE = 16
ROT_TYPE = 15
G = 9.80665

def sensor_frame(df, sensor_type):
    part = df[df["sensor_type"] == sensor_type].copy()
    part = part.sort_values("event_timestamp_ns").drop_duplicates("event_timestamp_ns")
    return part.reset_index(drop=True)

def corrected_xyz(frame):
    raw = frame[["raw_0", "raw_1", "raw_2"]].to_numpy(float)
    bias = frame[["raw_3", "raw_4", "raw_5"]].to_numpy(float)
    # Uncalibrated sensor convention: first XYZ are measurements, next XYZ bias.
    return raw - bias

def quaternion_delta_deg(rot, start_ns, end_ns):
    if len(rot) < 2:
        return float("nan")
    q = rot[["raw_0", "raw_1", "raw_2", "raw_3"]].to_numpy(float)
    t = rot["event_timestamp_ns"].to_numpy(np.int64)
    i0 = int(np.argmin(np.abs(t - start_ns)))
    i1 = int(np.argmin(np.abs(t - end_ns)))
    q0, q1 = q[i0], q[i1]
    n0, n1 = np.linalg.norm(q0), np.linalg.norm(q1)
    if n0 == 0 or n1 == 0:
        return float("nan")
    dot = abs(float(np.dot(q0/n0, q1/n1)))
    return float(np.degrees(2*np.arccos(np.clip(dot, -1.0, 1.0))))

def dominant_frequency(signal, dt):
    if len(signal) < 8 or dt <= 0:
        return float("nan")
    x = np.asarray(signal, float)
    x = x - np.mean(x)
    window = np.hanning(len(x))
    spec = np.abs(np.fft.rfft(x * window))
    freq = np.fft.rfftfreq(len(x), d=dt)
    if len(spec) <= 1:
        return float("nan")
    spec[0] = 0
    return float(freq[int(np.argmax(spec))])

def detect_events(t_s, residual, on_threshold, off_threshold, min_duration, merge_gap):
    active = residual >= on_threshold
    # Hysteresis: once started, remain active until below lower threshold.
    events, start = [], None
    for i, value in enumerate(residual):
        if start is None and value >= on_threshold:
            start = i
        elif start is not None and value < off_threshold:
            end = i - 1
            if end >= start and t_s[end] - t_s[start] >= min_duration:
                events.append([start, end])
            start = None
    if start is not None:
        end = len(residual) - 1
        if end >= start and t_s[end] - t_s[start] >= min_duration:
            events.append([start, end])
    if not events:
        return []
    merged = [events[0]]
    for s, e in events[1:]:
        ps, pe = merged[-1]
        if t_s[s] - t_s[pe] <= merge_gap:
            merged[-1][1] = e
        else:
            merged.append([s, e])
    return merged

def analyze(path, outdir, threshold, off_ratio, min_duration, merge_gap):
    df = pd.read_csv(path)
    required = {"event_timestamp_ns","callback_timestamp_ns","delivery_delay_ns","sensor_type",
                "raw_0","raw_1","raw_2","raw_3","raw_4","raw_5"}
    missing = required - set(df.columns)
    if missing:
        raise ValueError(f"{path}: missing columns {sorted(missing)}")

    acc = sensor_frame(df, ACC_TYPE)
    gyro = sensor_frame(df, GYRO_TYPE)
    rot = sensor_frame(df, ROT_TYPE)
    if len(acc) < 3:
        raise ValueError(f"{path}: no usable accelerometer samples (sensor_type={ACC_TYPE})")

    ta_ns = acc.event_timestamp_ns.to_numpy(np.int64)
    ta = (ta_ns - ta_ns[0]) / 1e9
    a = corrected_xyz(acc)
    # Robust stationary/reference vector. Residual magnitude captures dynamic
    # changes without assuming which physical axis the fixture calls X/Y/Z.
    baseline = np.median(a, axis=0)
    residual_vec = a - baseline
    residual = np.linalg.norm(residual_vec, axis=1)

    ranges = detect_events(ta, residual, threshold, threshold*off_ratio,
                           min_duration, merge_gap)
    gyro_t_ns = gyro.event_timestamp_ns.to_numpy(np.int64) if len(gyro) else np.array([], dtype=np.int64)
    gyro_t = (gyro_t_ns - ta_ns[0]) / 1e9 if len(gyro) else np.array([])
    g = corrected_xyz(gyro) if len(gyro) else np.empty((0,3))
    events = []
    for idx, (s,e) in enumerate(ranges, 1):
        start_ns, end_ns = int(ta_ns[s]), int(ta_ns[e])
        peak_i = s + int(np.argmax(residual[s:e+1]))
        peak_vec = residual_vec[peak_i]
        seg = residual[s:e+1]
        dt = float(np.median(np.diff(ta[s:e+1]))) if e-s >= 1 else float("nan")
        # Rise time: first 10% to peak; decay: peak to last 10% crossing.
        peak_val = float(residual[peak_i])
        pre = np.where(residual[s:peak_i+1] >= max(0.1*peak_val, 0.05))[0]
        rise = float(ta[peak_i] - ta[s + int(pre[0])]) if len(pre) else float("nan")
        post = np.where(residual[peak_i:e+1] <= max(0.1*peak_val, 0.05))[0]
        decay = float(ta[peak_i + int(post[0])] - ta[peak_i]) if len(post) else float("nan")

        gm = (gyro_t >= ta[s]) & (gyro_t <= ta[e]) if len(gyro_t) else np.zeros(0,dtype=bool)
        gseg = g[gm] if len(gyro_t) else np.empty((0,3))
        gyro_peak = np.max(np.abs(gseg), axis=0) if len(gseg) else [np.nan]*3
        gyro_mag_peak = float(np.max(np.linalg.norm(gseg,axis=1))) if len(gseg) else float("nan")
        freq = dominant_frequency(seg, dt) if np.isfinite(dt) else float("nan")
        score = float(min(100.0, 100.0 * peak_val / max(threshold*3, 1e-9)))
        events.append({
            "event_id": idx, "event_start_s": float(ta[s]), "event_end_s": float(ta[e]),
            "event_start_ns": start_ns, "event_end_ns": end_ns,
            "duration_s": float(ta[e]-ta[s]), "rise_time_s": rise, "decay_time_s": decay,
            "peak_residual_m_s2": peak_val,
            "peak_accel_x_m_s2": float(np.max(np.abs(residual_vec[s:e+1,0]))),
            "peak_accel_y_m_s2": float(np.max(np.abs(residual_vec[s:e+1,1]))),
            "peak_accel_z_m_s2": float(np.max(np.abs(residual_vec[s:e+1,2]))),
            "peak_gyro_x_rad_s": float(gyro_peak[0]), "peak_gyro_y_rad_s": float(gyro_peak[1]),
            "peak_gyro_z_rad_s": float(gyro_peak[2]), "peak_gyro_magnitude_rad_s": gyro_mag_peak,
            "dominant_frequency_hz": freq,
            "orientation_delta_deg": quaternion_delta_deg(rot, start_ns, end_ns),
            "event_score_0_100": score,
            "samples_accel": int(e-s+1)
        })
    for i in range(len(events)):
        events[i]["repeat_interval_s"] = (events[i]["event_start_s"] - events[i-1]["event_start_s"]) if i else np.nan

    outdir.mkdir(parents=True, exist_ok=True)
    stem = Path(path).stem
    event_df = pd.DataFrame(events)
    event_csv = outdir / f"{stem}_events.csv"
    event_df.to_csv(event_csv, index=False)

    # Full timeline plot: residual magnitude, XYZ residual, detected intervals.
    fig, axes = plt.subplots(2, 1, figsize=(14, 8), sharex=True)
    axes[0].plot(ta, residual, linewidth=0.8, label="|accel residual|")
    axes[0].axhline(threshold, linestyle="--", linewidth=1, label="threshold ON")
    axes[0].axhline(threshold*off_ratio, linestyle=":", linewidth=1, label="threshold OFF")
    for ev in events:
        axes[0].axvspan(ev["event_start_s"], ev["event_end_s"], alpha=0.18)
    axes[0].set_ylabel("m/s²"); axes[0].legend(loc="upper right"); axes[0].grid(True, alpha=.25)
    for k, name in enumerate("XYZ"):
        axes[1].plot(ta, residual_vec[:,k], linewidth=.75, label=f"Δa {name}")
    for ev in events:
        axes[1].axvspan(ev["event_start_s"], ev["event_end_s"], alpha=0.14)
    axes[1].set_xlabel("Czas od pierwszej próbki [s]")
    axes[1].set_ylabel("m/s²"); axes[1].legend(loc="upper right"); axes[1].grid(True, alpha=.25)
    fig.suptitle(f"{stem}: kandydaci zdarzeń (diagnostycznie)")
    fig.tight_layout()
    plot_path = outdir / f"{stem}_events.png"
    fig.savefig(plot_path, dpi=150); plt.close(fig)

    delay_ms = df.loc[df.sensor_type == ACC_TYPE, "delivery_delay_ns"].dropna().to_numpy(float)/1e6
    dt_ms = np.diff(ta)*1000
    summary = {
        "file": Path(path).name, "rows_total": int(len(df)), "accel_samples": int(len(acc)),
        "gyro_samples": int(len(gyro)), "rotation_vector_samples": int(len(rot)),
        "duration_s": float(ta[-1]), "baseline_accel_xyz_m_s2": baseline.tolist(),
        "threshold_on_m_s2": threshold, "threshold_off_m_s2": threshold*off_ratio,
        "candidate_event_count": len(events),
        "sample_period_ms_median": float(np.median(dt_ms)) if len(dt_ms) else None,
        "sample_period_ms_p95": float(np.percentile(dt_ms,95)) if len(dt_ms) else None,
        "callback_delay_ms_median": float(np.median(delay_ms)) if len(delay_ms) else None,
        "callback_delay_ms_p95": float(np.percentile(delay_ms,95)) if len(delay_ms) else None,
        "callback_delay_ms_max": float(np.max(delay_ms)) if len(delay_ms) else None,
        "events_csv": event_csv.name, "plot": plot_path.name
    }
    (outdir / f"{stem}_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    return summary, event_df, plot_path

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("csv", nargs="+", help="Android IMU CSV file(s)")
    ap.add_argument("--out", default="imu_analysis", help="output directory")
    ap.add_argument("--threshold", type=float, default=0.8, help="accel residual ON threshold [m/s^2]")
    ap.add_argument("--off-ratio", type=float, default=0.5, help="OFF threshold as fraction of ON")
    ap.add_argument("--min-duration", type=float, default=0.02, help="minimum event duration [s]")
    ap.add_argument("--merge-gap", type=float, default=0.06, help="merge events separated by at most this gap [s]")
    args = ap.parse_args()
    outdir = Path(args.out)
    summaries = []
    for file in args.csv:
        summary, events, plot = analyze(file, outdir, args.threshold, args.off_ratio,
                                        args.min_duration, args.merge_gap)
        summaries.append(summary)
        print(f"\n{summary['file']}: {summary['candidate_event_count']} kandydatów zdarzeń")
        print(f"  okres próbkowania median/P95: {summary['sample_period_ms_median']:.3f} / {summary['sample_period_ms_p95']:.3f} ms")
        print(f"  callback delay median/P95/max: {summary['callback_delay_ms_median']:.3f} / {summary['callback_delay_ms_p95']:.3f} / {summary['callback_delay_ms_max']:.3f} ms")
        print(f"  CSV: {outdir / (Path(file).stem + '_events.csv')}")
        print(f"  PNG: {plot}")
    (outdir / "all_summaries.json").write_text(json.dumps(summaries, indent=2), encoding="utf-8")

if __name__ == "__main__":
    main()
