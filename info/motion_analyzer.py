#!/usr/bin/env python3
"""Offline IMU + STM32 motion-detector analyzer for robot_motion_stack CSV logs.

Reads the Android/USB probe CSV (IMU, MOTION_RESULT, BATCH_DIAG rows),
replays the current bench detector in batch order, and compares replayed
triggers with STM32 output. Also emits sensor timing, axis and event reports.

Dependencies: pandas, numpy, matplotlib (plots optional with --no-plots).
"""
from __future__ import annotations
import argparse, ast, json
from pathlib import Path
import numpy as np
import pandas as pd

ACC_ANDROID = 35
GYRO_ANDROID = 16
ROT_ANDROID = 15


def parse_values(value):
    if pd.isna(value):
        return []
    try:
        out = ast.literal_eval(value) if isinstance(value, str) else value
        return [float(x) for x in out]
    except (ValueError, SyntaxError, TypeError):
        return []


def load_log(path: Path):
    df = pd.read_csv(path)
    required = {"kind", "event_timestamp_ns", "sensor_type", "sample_sequence", "raw_values",
                "czar_sequence", "event_type", "trigger_sample_sequence", "trigger_event_timestamp_ns",
                "records_received", "records_used", "records_rejected", "queue_size_before",
                "queue_size_after", "batch_record_count", "oldest_event_age_ms", "rtt_ns"}
    missing = required - set(df.columns)
    if missing:
        raise ValueError(f"{path}: missing columns: {sorted(missing)}")
    return df


def collect_batches(df):
    """Reconstruct batches by consuming IMU rows until each MOTION_RESULT row."""
    batches, current = [], []
    for row in df.itertuples(index=False):
        if row.kind == "IMU":
            current.append(row._asdict())
        elif row.kind in ("MOTION_RESULT", "MOTION_RESULT_V2"):
            seq = int(row.czar_sequence) if pd.notna(row.czar_sequence) else len(batches)
            batches.append({"sequence": seq, "records": current, "result": row._asdict(), "result_kind": row.kind, "diag": None})
            current = []
        elif row.kind == "BATCH_DIAG" and batches:
            batches[-1]["diag"] = row._asdict()
    if current:
        raise ValueError(f"Trailing {len(current)} IMU rows not associated with a MOTION_RESULT")
    return batches


def simulate_firmware(batches, impact_on=25.0, impact_rearm=15.0,
                      lift_on=14.0, lift_rearm=10.0, lift_persist_ms=60.0):
    """Replay current robot_motion_bench.c detect_batch() ordering and latch state.

    Android uncalibrated acceleration (type 35) maps to firmware sensor ID 1.
    Current firmware consumes values[0:3] directly, without bias subtraction.
    """
    impact_latched = False
    lift_latched = False
    lift_since_ns = 0
    lift_direction = 0
    persist_ns = int(lift_persist_ms * 1e6)
    replay = []
    for batch in batches:
        if batch.get("result_kind") == "MOTION_RESULT_V2":
            real = batch["result"]
            detail = str(real.get("detail") or "")
            axis_id = None
            config_id = None
            for token in detail.split(";"):
                if token.startswith("axis_id="):
                    try:
                        axis_id = int(token.split("=", 1)[1])
                    except ValueError:
                        pass
                elif token.startswith("config_id="):
                    try:
                        config_id = int(token.split("=", 1)[1])
                    except ValueError:
                        pass
            records = batch["records"]
            replay.append({
                "czar_sequence": batch["sequence"],
                "detector_version": "V2",
                "replay_supported": False,
                "replay_event_type": np.nan,
                "replay_trigger_sample_sequence": np.nan,
                "replay_trigger_event_timestamp_ns": np.nan,
                "stm32_event_type": int(real.get("event_type") or 0),
                "stm32_axis_id": axis_id,
                "stm32_config_id": config_id,
                "stm32_trigger_sample_sequence": int(real.get("trigger_sample_sequence") or 0),
                "stm32_trigger_event_timestamp_ns": int(real.get("trigger_event_timestamp_ns") or 0),
                "replay_matches_stm32": np.nan,
                "records_received_replay": len(records),
                "records_used_replay": int(real.get("records_used") or 0),
                "records_rejected_replay": int(real.get("records_rejected") or 0),
                "records_used_stm32": int(real.get("records_used") or 0),
                "records_rejected_stm32": int(real.get("records_rejected") or 0),
                "impact_latched_after_batch": np.nan,
                "lift_latched_after_batch": np.nan,
                "lift_direction_after_batch": np.nan,
                "lift_since_ns_after_batch": np.nan,
            })
            continue

        found = False
        event_type = 0
        trigger = None
        used = rejected = 0
        records = sorted(batch["records"], key=lambda x: int(x.get("event_timestamp_ns") or 0))
        for rec in records:
            if rec.get("sensor_type") != ACC_ANDROID:
                rejected += 1
                continue
            vals = parse_values(rec.get("raw_values"))
            if len(vals) < 3 or not np.all(np.isfinite(vals[:3])):
                rejected += 1
                continue
            x, y, z = vals[:3]
            mag2 = x*x + y*y + z*z
            used += 1
            ts = int(rec.get("event_timestamp_ns") or 0)

            # Mirror C ordering exactly. event_found is local to this batch.
            if mag2 >= impact_on*impact_on and not impact_latched and ts != 0:
                event_type, trigger, found = 1, rec, True
            if mag2 <= impact_rearm*impact_rearm:
                impact_latched = False
            elif found:
                impact_latched = True

            direction = 1 if z >= lift_on else (-1 if z <= -lift_on else 0)
            if direction == 0:
                if -lift_rearm < z < lift_rearm:
                    lift_since_ns = 0
                    lift_direction = 0
                    lift_latched = False
            elif not lift_latched:
                if lift_direction != direction or lift_since_ns == 0:
                    lift_direction = direction
                    lift_since_ns = ts
                elif (not found and ts >= lift_since_ns and
                      ts - lift_since_ns >= persist_ns and ts != 0):
                    event_type, trigger, found = 2, rec, True
                    lift_latched = True

        real = batch["result"]
        real_type = int(real.get("event_type") or 0)
        real_trigger_seq = int(real.get("trigger_sample_sequence") or 0)
        real_trigger_ts = int(real.get("trigger_event_timestamp_ns") or 0)
        replay.append({
            "czar_sequence": batch["sequence"],
            "detector_version": "V1",
            "replay_supported": True,
            "stm32_axis_id": 0,
            "stm32_config_id": np.nan,
            "replay_event_type": event_type,
            "replay_trigger_sample_sequence": int(trigger.get("sample_sequence") or 0) if trigger else 0,
            "replay_trigger_event_timestamp_ns": int(trigger.get("event_timestamp_ns") or 0) if trigger else 0,
            "stm32_event_type": real_type,
            "stm32_trigger_sample_sequence": real_trigger_seq,
            "stm32_trigger_event_timestamp_ns": real_trigger_ts,
            "replay_matches_stm32": bool(event_type == real_type and
                (event_type == 0 or (trigger is not None and
                 int(trigger.get("sample_sequence") or 0) == real_trigger_seq and
                 int(trigger.get("event_timestamp_ns") or 0) == real_trigger_ts))),
            "records_received_replay": len(records),
            "records_used_replay": used,
            "records_rejected_replay": rejected,
            "records_used_stm32": int(real.get("records_used") or 0),
            "records_rejected_stm32": int(real.get("records_rejected") or 0),
            "impact_latched_after_batch": impact_latched,
            "lift_latched_after_batch": lift_latched,
            "lift_direction_after_batch": lift_direction,
            "lift_since_ns_after_batch": lift_since_ns,
        })
    return pd.DataFrame(replay)


def sensor_report(imu):
    out = []
    for st, group in imu.groupby("sensor_type"):
        g = group.sort_values("event_timestamp_ns")
        dt = g.event_timestamp_ns.diff().dropna().to_numpy(float)/1e6
        out.append({"sensor_type": int(st), "samples": len(g),
                    "period_ms_median": float(np.median(dt)) if len(dt) else None,
                    "period_ms_p95": float(np.percentile(dt,95)) if len(dt) else None,
                    "period_ms_max": float(np.max(dt)) if len(dt) else None})
    return out


def axis_report(imu):
    acc = imu[imu.sensor_type == ACC_ANDROID].copy()
    acc["v"] = acc.raw_values.map(parse_values)
    valid = acc[acc.v.map(lambda x: len(x) >= 3)].copy()
    xyz = np.array([v[:3] for v in valid.v], dtype=float)
    result = {}
    for i, axis in enumerate("xyz"):
        x = xyz[:, i]
        result[axis] = {"min": float(np.min(x)), "p01": float(np.percentile(x,1)),
                        "median": float(np.median(x)), "p95": float(np.percentile(x,95)),
                        "p99": float(np.percentile(x,99)), "max": float(np.max(x))}
    mag = np.linalg.norm(xyz, axis=1)
    result["raw_magnitude"] = {"median": float(np.median(mag)), "p90": float(np.percentile(mag,90)),
        "p95": float(np.percentile(mag,95)), "p99": float(np.percentile(mag,99)),
        "max": float(np.max(mag)), "count_ge_25": int(np.sum(mag >= 25)),
        "count_gt_15": int(np.sum(mag > 15))}
    return result


def make_plots(imu, replay, outdir, stem):
    import matplotlib.pyplot as plt
    acc = imu[imu.sensor_type == ACC_ANDROID].copy().sort_values("event_timestamp_ns")
    acc["v"] = acc.raw_values.map(parse_values)
    acc = acc[acc.v.map(lambda x: len(x) >= 3)].copy()
    xyz = np.array([v[:3] for v in acc.v], float)
    t = (acc.event_timestamp_ns.to_numpy(np.int64)-int(acc.event_timestamp_ns.min()))/1e9
    fig, ax = plt.subplots(figsize=(15,6))
    for i, name in enumerate("XYZ"):
        ax.plot(t, xyz[:,i], linewidth=.65, label=f"raw {name}")
    for ev in replay[replay.stm32_event_type > 0].itertuples():
        ts = getattr(ev,"stm32_trigger_event_timestamp_ns")
        if ts:
            ax.axvline((ts-int(acc.event_timestamp_ns.min()))/1e9, alpha=.25, linewidth=.8)
    ax.set_xlabel("Czas od pierwszej próbki [s]"); ax.set_ylabel("m/s²")
    ax.set_title(f"{stem}: akcelerometr raw XYZ i rzeczywiste wyzwolenia STM32")
    ax.grid(True, alpha=.25); ax.legend(ncol=3); fig.tight_layout()
    p1=outdir/f"{stem}_axes_and_triggers.png"; fig.savefig(p1,dpi=150); plt.close(fig)

    v1 = replay[replay.replay_supported == True]
    fig, ax = plt.subplots(figsize=(15,4))
    if len(v1):
        ax.step(v1.czar_sequence, v1.stm32_event_type, where="mid", label="STM32 V1")
        ax.step(v1.czar_sequence, v1.replay_event_type, where="mid", linestyle="--", label="V1 replay")
        ax.set_yticks([0,1,2], ["NONE","IMPACT","LIFT_Z"])
    else:
        ax.text(0.5, 0.5, "No V1 batches in this session", ha="center", va="center",
                transform=ax.transAxes)
    ax.set_xlabel("CZAR sequence"); ax.set_ylabel("V1 event_type")
    ax.set_title(f"{stem}: frozen V1 replay (V2 batches excluded)")
    ax.grid(True, alpha=.25); ax.legend(); fig.tight_layout()
    p2=outdir/f"{stem}_replay_compare.png"; fig.savefig(p2,dpi=150); plt.close(fig)

    v2 = replay[(replay.detector_version == "V2") & (replay.stm32_event_type > 0)]
    if len(v2):
        fig, ax = plt.subplots(figsize=(15,4))
        for row in v2.itertuples():
            axis = int(row.stm32_axis_id) if pd.notna(row.stm32_axis_id) else 0
            config = int(row.stm32_config_id) if pd.notna(row.stm32_config_id) else 0
            label = f"type={int(row.stm32_event_type)} axis={axis} config={config}"
            ax.axvline(row.czar_sequence, alpha=.25)
            ax.text(row.czar_sequence, 0.8, label, rotation=90, fontsize=7)
        ax.set_ylim(0, 1)
        ax.set_xlabel("CZAR sequence"); ax.set_yticks([])
        ax.set_title(f"{stem}: adaptive V2 events by axis/config")
        ax.grid(True, alpha=.25); fig.tight_layout()
        p3=outdir/f"{stem}_v2_events.png"; fig.savefig(p3,dpi=150); plt.close(fig)
        return [p1.name,p2.name,p3.name]
    return [p1.name,p2.name]


def analyze(path, outdir, args):
    df=load_log(path)
    imu=df[df.kind=="IMU"].copy()
    mr=df[df.kind.isin(["MOTION_RESULT", "MOTION_RESULT_V2"])].copy()
    mr_v1=mr[mr.kind=="MOTION_RESULT"].copy()
    mr_v2=mr[mr.kind=="MOTION_RESULT_V2"].copy()
    diag=df[df.kind=="BATCH_DIAG"].copy()
    batches=collect_batches(df)
    replay=simulate_firmware(batches,args.impact_on,args.impact_rearm,args.lift_on,args.lift_rearm,args.lift_persist_ms)
    outdir.mkdir(parents=True,exist_ok=True)
    stem=path.stem
    replay_path=outdir/f"{stem}_detector_replay.csv"; replay.to_csv(replay_path,index=False)
    trigger_rows=mr[mr.event_type.fillna(0)>0]
    v1_replay=replay[replay.replay_supported == True]
    mismatches=v1_replay[~v1_replay.replay_matches_stm32]
    rtt=mr.rtt_ns.dropna().to_numpy(float)/1e6
    q={"queue_before_max":int(diag.queue_size_before.max()),
       "queue_after_max":int(diag.queue_size_after.max()),
       "queue_drops_final":int(diag.queue_drops_total.dropna().max()),
       "oldest_age_ms_p95":float(diag.oldest_event_age_ms.quantile(.95)),
       "oldest_age_ms_max":float(diag.oldest_event_age_ms.max()),
       "batch_size_median":float(diag.batch_record_count.median()),
       "batch_collect_ms_median":float(diag.batch_collect_duration_ns.median()/1e6)}
    summary={"file":path.name,"rows_total":len(df),
      "duration_s":float((imu.event_timestamp_ns.max()-imu.event_timestamp_ns.min())/1e9),
      "imu_rows":len(imu),"motion_results":len(mr),"batch_diag_rows":len(diag),
      "sensor_timing":sensor_report(imu),"accel_axis_and_magnitude":axis_report(imu),
      "stm32_event_count":len(trigger_rows),
      "v1_result_rows":len(mr_v1),"v2_result_rows":len(mr_v2),
      "v1_event_count":int((mr_v1.event_type.fillna(0)>0).sum()),
      "v2_event_count":int((mr_v2.event_type.fillna(0)>0).sum()),
      "v1_event_types":{str(int(k)):int(v) for k,v in mr_v1[mr_v1.event_type.fillna(0)>0].event_type.value_counts().items()},
      "v2_event_types":{str(int(k)):int(v) for k,v in mr_v2[mr_v2.event_type.fillna(0)>0].event_type.value_counts().items()},
      "trigger_sensor_ids":{str(int(k)):int(v) for k,v in trigger_rows.trigger_sensor_id.value_counts().items()},
      "records_received_sum":int(mr.records_received.sum()),"records_used_sum":int(mr.records_used.sum()),
      "records_rejected_sum":int(mr.records_rejected.sum()),
      "rtt_ms":{"median":float(np.median(rtt)),"p95":float(np.percentile(rtt,95)),"max":float(np.max(rtt))},
      "batch_diagnostics":q,
      "v1_replay_exact_matches":int(v1_replay.replay_matches_stm32.sum()),
      "v1_replay_batches":len(v1_replay),
      "v1_replay_mismatch_count":len(mismatches),
      "v2_replay_supported":False,
      "replay_batches":len(replay),
      "replay_csv":replay_path.name,
      "thresholds":{"impact_on_m_s2":args.impact_on,"impact_rearm_m_s2":args.impact_rearm,
        "lift_z_on_m_s2":args.lift_on,"lift_z_rearm_m_s2":args.lift_rearm,
        "lift_persistence_ms":args.lift_persist_ms},
      "interpretation":"V1 is replayed exactly. V2 events are parsed/reported but not replayed until the session CONFIG_SET history is available. Diagnostic only; not a safety classifier."}
    (outdir/f"{stem}_summary.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")
    if len(mismatches): mismatches.to_csv(outdir/f"{stem}_replay_mismatches.csv",index=False)
    plots=[] if args.no_plots else make_plots(imu,replay,outdir,stem)
    return summary, replay, plots


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("csv",nargs="+",type=Path)
    ap.add_argument("--out",type=Path,default=Path("motion_analysis"))
    ap.add_argument("--impact-on",type=float,default=25.0)
    ap.add_argument("--impact-rearm",type=float,default=15.0)
    ap.add_argument("--lift-on",type=float,default=14.0)
    ap.add_argument("--lift-rearm",type=float,default=10.0)
    ap.add_argument("--lift-persist-ms",type=float,default=60.0)
    ap.add_argument("--no-plots",action="store_true")
    args=ap.parse_args()
    summaries=[]
    for path in args.csv:
        s,_,plots=analyze(path,args.out,args)
        summaries.append(s)
        print(f"\n{s['file']}: events V1/V2={s['v1_event_count']}/{s['v2_event_count']}; "
              f"V1 replay {s['v1_replay_exact_matches']}/{s['v1_replay_batches']}")
        print(f"  użyte/odrzucone wg STM32: {s['records_used_sum']}/{s['records_rejected_sum']}")
        print(f"  RTT med/P95/max: {s['rtt_ms']['median']:.3f}/{s['rtt_ms']['p95']:.3f}/"
              f"{s['rtt_ms']['max']:.3f} ms")
        print(f"  summary: {args.out/(path.stem+'_summary.json')}")
        if plots: print(f"  plots: {', '.join(plots)}")
    args.out.mkdir(parents=True,exist_ok=True)
    (args.out/"all_summaries.json").write_text(json.dumps(summaries,indent=2),encoding="utf-8")


if __name__=="__main__":
    main()
