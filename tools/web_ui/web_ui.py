import os
import re
import sys
import ctypes
import subprocess
import shutil
import threading
from flask import Flask, render_template_string, request, redirect, flash, jsonify

app = Flask(__name__)
app.secret_key = "aivision_secret_key"

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))

# Автоопределение рабочей папки с node_graphs.ini
candidate_dirs = [
    SCRIPT_DIR,
    os.path.abspath(os.path.join(SCRIPT_DIR, "../../build/dml/Release")),
    os.path.abspath(os.path.join(SCRIPT_DIR, "../../build/Release")),
    os.path.abspath(os.path.join(SCRIPT_DIR, "../../build/trt/Release")),
]
WORK_DIR = SCRIPT_DIR
for d in candidate_dirs:
    if os.path.exists(os.path.join(d, "node_graphs.ini")):
        WORK_DIR = d
        break

CONFIG_FILE = os.path.join(WORK_DIR, "node_graphs.ini")
CONFIG_INI_FILE = os.path.join(WORK_DIR, "config.ini")
PROFILES_DIR = os.path.join(WORK_DIR, "profiles")
os.makedirs(PROFILES_DIR, exist_ok=True)

def get_profiles_list():
    if not os.path.exists(PROFILES_DIR):
        return []
    return [f[:-4] for f in sorted(os.listdir(PROFILES_DIR)) if f.endswith(".ini")]

def send_f4_hotkey():
    """Эмулирует нажатие F4 для горячей перезагрузки в ai.exe"""
    VK_F4 = 0x73
    KEYEVENTF_KEYUP = 0x0002
    try:
        ctypes.windll.user32.keybd_event(VK_F4, 0, 0, 0)
        ctypes.windll.user32.keybd_event(VK_F4, 0, KEYEVENTF_KEYUP, 0)
    except Exception as e:
        print(f"Не удалось отправить F4: {e}")

def parse_node_graphs():
    """Парсит node_graphs.ini с сохранением строк"""
    if not os.path.exists(CONFIG_FILE):
        return None, []

    with open(CONFIG_FILE, "r", encoding="utf-8") as f:
        lines = f.readlines()

    entries = []
    current_page = "Aim Graph"
    current_node = "1"

    param_re = re.compile(r'^\s*PARAM\s+"([^"]+)"\s+(.+)$')
    text_re = re.compile(r'^\s*TEXT\s+"([^"]+)"\s+"([^"]*)"\s*$')
    page_re = re.compile(r'^\s*PAGE\s+\d+\s+\d+\s+\d+\s+"([^"]+)"')
    node_re = re.compile(r'^\s*NODE\s+(\d+)')

    for idx, raw_line in enumerate(lines):
        line = raw_line.strip()
        m_page = page_re.match(line)
        if m_page:
            current_page = m_page.group(1)
            continue

        m_node = node_re.match(line)
        if m_node:
            current_node = m_node.group(1)
            continue

        m_param = param_re.match(line)
        if m_param:
            entries.append({
                "line_idx": idx,
                "type": "PARAM",
                "page": current_page,
                "node": current_node,
                "key": m_param.group(1),
                "val": m_param.group(2).strip()
            })
            continue

        m_text = text_re.match(line)
        if m_text:
            entries.append({
                "line_idx": idx,
                "type": "TEXT",
                "page": current_page,
                "node": current_node,
                "key": m_text.group(1),
                "val": m_text.group(2).strip()
            })
            continue

    return lines, entries

def extract_parameters(entries):
    essential = {}
    
    for e in entries:
        p = e["page"]
        n = e["node"]
        k = e["key"]
        
        if p == "Aim Graph":
            if n == "38" and k in ("sens", "yaw", "pitch", "fov_x", "fov_y"):
                essential[f"aim_{k}"] = e
            elif n == "28" and k in ("head_y_offset", "body_y_offset"):
                essential[f"aim_{k}"] = e
            elif n == "9" and k in ("min_speed", "max_speed", "near_radius", "snap_radius", "snap_boost", "exponent"):
                essential[f"speed_{k}"] = e
            elif n == "11" and k in ("enabled", "wind_G", "wind_W", "wind_M", "wind_D"):
                essential[f"wind_{k}"] = e
        elif p == "Vision":
            if n == "13" and k == "game_overlay_max_fps":
                essential["vis_overlay_fps"] = e
            elif n == "16" and k == "game_overlay_draw_boxes":
                essential["vis_draw_boxes"] = e
            elif n == "16" and k == "game_overlay_box_thickness":
                essential["vis_box_thickness"] = e
            elif n == "17" and k == "game_overlay_draw_circle_fov":
                essential["vis_draw_circle"] = e
            elif n == "18" and k == "game_overlay_draw_future":
                essential["vis_draw_future"] = e
            elif n == "21" and k == "game_overlay_show_target_correction":
                essential["vis_show_correction"] = e
            elif n == "30" and k in ("enabled", "collect_output_dir", "auto_label_data", "collect_save_every_n_frames", "collect_only_when_aimbot_running", "collect_jpeg_quality"):
                essential[f"data_{k}"] = e
            elif n == "1" and k in ("detection_resolution", "capture_fps"):
                essential[f"vision_{k}"] = e
            elif n == "2" and k in ("model_path", "confidence_threshold"):
                essential[f"vision_{k}"] = e

    return essential

HTML_TEMPLATE = """
<!DOCTYPE html>
<html lang="ru">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>AiVision</title>
    <style>
        :root {
            --bg-page: #09090b;
            --bg-card: #121215;
            --bg-card-subtle: #18181b;
            --bg-inset: #0d0d10;
            --border: #222226;
            --border-highlight: #323238;
            --border-subtle: rgba(255, 255, 255, 0.05);
            --accent: #ffffff;
            --accent-muted: #27272a;
            --accent-red: #f43f5e;
            --accent-amber: #d97706;
            --text-title: #ffffff;
            --text-body: #a1a1aa;
            --text-muted: #71717a;
        }

        * {
            box-sizing: border-box;
            margin: 0;
            padding: 0;
            font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", sans-serif;
        }

        body {
            background-color: var(--bg-page);
            color: var(--text-title);
            min-height: 100vh;
            padding: 24px;
            -webkit-font-smoothing: antialiased;
        }

        .container {
            max-width: 1060px;
            margin: 0 auto;
        }

        /* HEADER */
        .header {
            display: flex;
            align-items: center;
            justify-content: space-between;
            padding-bottom: 18px;
            border-bottom: 1px solid var(--border);
            margin-bottom: 20px;
            flex-wrap: wrap;
            gap: 16px;
        }

        .logo-group {
            display: flex;
            align-items: center;
            gap: 16px;
        }

        .logo-group h1 {
            font-size: 1.45rem;
            font-weight: 700;
            letter-spacing: -0.4px;
            color: #ffffff;
        }

        /* LANGUAGE SWITCHER */
        .lang-switch {
            display: flex;
            background: var(--bg-inset);
            border: 1px solid var(--border);
            border-radius: 6px;
            padding: 2px;
        }

        .lang-btn {
            background: transparent;
            border: none;
            color: var(--text-muted);
            padding: 4px 10px;
            font-size: 0.75rem;
            font-weight: 700;
            border-radius: 4px;
            cursor: pointer;
            transition: all 0.15s ease;
        }

        .lang-btn.active {
            background: #ffffff;
            color: #000000;
            box-shadow: 0 1px 3px rgba(0, 0, 0, 0.4);
        }

        .header-actions {
            display: flex;
            align-items: center;
            gap: 12px;
        }

        .badge-core {
            background: var(--bg-card-subtle);
            color: var(--text-body);
            border: 1px solid var(--border);
            border-radius: 20px;
            padding: 4px 12px;
            font-size: 0.72rem;
            font-weight: 600;
            letter-spacing: 0.4px;
            text-transform: uppercase;
        }

        .btn-shutdown {
            background: rgba(244, 63, 94, 0.08);
            color: #f87171;
            border: 1px solid rgba(244, 63, 94, 0.2);
            border-radius: 6px;
            padding: 7px 14px;
            font-size: 0.8rem;
            font-weight: 600;
            cursor: pointer;
            transition: all 0.15s ease;
        }
        .btn-shutdown:hover {
            background: #dc2626;
            color: white;
            border-color: #dc2626;
        }

        /* PROFILE TOOLBAR */
        .profile-bar {
            background: var(--bg-card);
            border: 1px solid var(--border);
            border-radius: 10px;
            padding: 12px 18px;
            margin-bottom: 24px;
            display: flex;
            align-items: center;
            justify-content: space-between;
            flex-wrap: wrap;
            gap: 12px;
        }

        .profile-section {
            display: flex;
            align-items: center;
            gap: 10px;
            flex-wrap: wrap;
        }

        .profile-section label {
            font-size: 0.88rem;
            font-weight: 600;
            color: var(--text-body);
        }

        .profile-select {
            padding: 7px 12px;
            border-radius: 6px;
            background: var(--bg-inset);
            border: 1px solid var(--border);
            color: #fff;
            font-size: 0.88rem;
            min-width: 140px;
        }

        .btn {
            padding: 7px 14px;
            border-radius: 6px;
            font-size: 0.85rem;
            font-weight: 600;
            cursor: pointer;
            border: none;
            transition: all 0.15s ease;
            display: inline-flex;
            align-items: center;
            gap: 6px;
        }

        .btn-primary { background: #ffffff; color: #000000; }
        .btn-primary:hover { background: #e4e4e7; }

        .btn-success {
            background: #ffffff;
            color: #000000;
            font-weight: 700;
            box-shadow: 0 2px 10px rgba(255, 255, 255, 0.12);
        }
        .btn-success:hover {
            background: #e4e4e7;
            box-shadow: 0 4px 16px rgba(255, 255, 255, 0.22);
            transform: translateY(-1px);
        }

        .btn-secondary {
            background: var(--bg-card-subtle);
            color: var(--text-body);
            border: 1px solid var(--border);
        }
        .btn-secondary:hover {
            background: #27272a;
            border-color: #3f3f46;
            color: #ffffff;
        }

        .alert {
            background: #18181b;
            border: 1px solid #3f3f46;
            color: #ffffff;
            padding: 12px 18px;
            border-radius: 8px;
            margin-bottom: 20px;
            font-size: 0.88rem;
            font-weight: 500;
        }

        /* NAVIGATION TABS */
        .tabs {
            display: flex;
            gap: 8px;
            border-bottom: 1px solid var(--border);
            margin-bottom: 24px;
            overflow-x: auto;
            padding-bottom: 4px;
        }

        .tab-btn {
            background: transparent;
            border: none;
            color: var(--text-muted);
            padding: 10px 18px;
            font-size: 0.90rem;
            font-weight: 600;
            cursor: pointer;
            border-radius: 6px 6px 0 0;
            transition: all 0.15s ease;
            display: flex;
            align-items: center;
            gap: 8px;
            white-space: nowrap;
            border-bottom: 2px solid transparent;
            margin-bottom: -5px;
        }

        .tab-btn:hover {
            color: #ffffff;
            background: rgba(255, 255, 255, 0.03);
        }

        .tab-btn.active {
            color: #ffffff;
            border-bottom: 2px solid #ffffff;
            background: rgba(255, 255, 255, 0.05);
        }

        .tab-pane {
            display: none;
            animation: fadeIn 0.2s ease;
        }
        .tab-pane.active { display: block; }

        @keyframes fadeIn {
            from { opacity: 0; transform: translateY(4px); }
            to { opacity: 1; transform: translateY(0); }
        }

        /* LAYOUT CARDS */
        .card-grid {
            display: grid;
            grid-template-columns: repeat(auto-fit, minmax(320px, 1fr));
            gap: 18px;
            margin-bottom: 24px;
        }

        .card {
            background: var(--bg-card);
            border: 1px solid var(--border);
            border-radius: 10px;
            padding: 22px;
            transition: border-color 0.15s ease;
        }
        .card:hover { border-color: var(--border-highlight); }

        .card-title {
            font-size: 0.95rem;
            font-weight: 600;
            color: #ffffff;
            margin-bottom: 16px;
            display: flex;
            align-items: center;
            gap: 8px;
            letter-spacing: -0.2px;
        }

        /* VISUAL CANVAS & INTERACTIVES */
        .visual-container {
            background: var(--bg-page);
            border: 1px solid var(--border);
            border-radius: 8px;
            overflow: hidden;
            position: relative;
            margin-bottom: 16px;
            box-shadow: inset 0 2px 8px rgba(0,0,0,0.6);
        }

        canvas {
            display: block;
            width: 100%;
            height: auto;
        }

        .visual-legend {
            display: flex;
            flex-wrap: wrap;
            gap: 16px;
            padding: 10px 16px;
            background: var(--bg-inset);
            border-top: 1px solid var(--border);
            font-size: 0.78rem;
            color: var(--text-muted);
        }

        .legend-item { display: flex; align-items: center; gap: 6px; }
        .legend-dot { width: 8px; height: 8px; border-radius: 50%; }

        /* SLIDERS & CONTROLS */
        .field-group { margin-bottom: 16px; }
        .field-label {
            font-size: 0.86rem;
            font-weight: 500;
            color: var(--text-body);
            margin-bottom: 8px;
            display: block;
        }

        .slider-row {
            display: flex;
            align-items: center;
            gap: 12px;
        }

        .slider-row input[type="range"] {
            flex: 1;
            accent-color: #ffffff;
            height: 4px;
            border-radius: 2px;
            background: #27272a;
            outline: none;
            cursor: pointer;
        }

        .slider-row input[type="number"], .slider-row input[type="text"] {
            width: 78px;
            background: var(--bg-inset);
            border: 1px solid var(--border);
            border-radius: 6px;
            color: #fff;
            padding: 5px 8px;
            font-size: 0.85rem;
            font-family: ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace;
            text-align: right;
        }
        .slider-row input[type="number"]:focus, .slider-row input[type="text"]:focus {
            border-color: #52525b;
            outline: none;
        }

        /* SWITCH TOGGLE */
        .toggle-row {
            display: flex;
            align-items: center;
            justify-content: space-between;
            padding: 10px 0;
            border-bottom: 1px solid var(--border-subtle);
        }
        .toggle-row:last-child { border-bottom: none; }

        .toggle-title { font-size: 0.88rem; font-weight: 500; color: var(--text-body); }

        .switch {
            position: relative;
            display: inline-block;
            width: 44px;
            height: 24px;
        }
        .switch input { opacity: 0; width: 0; height: 0; }
        .slider-switch {
            position: absolute;
            cursor: pointer;
            top: 0; left: 0; right: 0; bottom: 0;
            background-color: #27272a;
            transition: .2s;
            border-radius: 24px;
            border: 1px solid var(--border);
        }
        .slider-switch:before {
            position: absolute;
            content: "";
            height: 16px; width: 16px;
            left: 3px; bottom: 3px;
            background-color: #71717a;
            transition: .2s;
            border-radius: 50%;
        }
        input:checked + .slider-switch {
            background-color: #ffffff;
            border-color: #ffffff;
        }
        input:checked + .slider-switch:before {
            transform: translateX(20px);
            background-color: #09090b;
        }

        /* INFO CALLOUT */
        .info-callout {
            background: #141418;
            border: 1px solid var(--border);
            border-radius: 8px;
            padding: 14px 18px;
            font-size: 0.84rem;
            color: var(--text-body);
            line-height: 1.55;
            margin-bottom: 16px;
        }
        .info-callout b { color: #ffffff; }

        /* BOTTOM STICKY SAVE */
        .save-bar {
            position: sticky;
            bottom: 16px;
            background: rgba(18, 18, 21, 0.88);
            backdrop-filter: blur(16px);
            -webkit-backdrop-filter: blur(16px);
            border: 1px solid var(--border);
            border-radius: 12px;
            padding: 14px 22px;
            display: flex;
            align-items: center;
            justify-content: space-between;
            box-shadow: 0 10px 30px rgba(0, 0, 0, 0.8);
            z-index: 100;
            margin-top: 24px;
        }

        .save-hint { font-size: 0.84rem; color: var(--text-muted); }

        .mannequin-container {
            display: flex;
            align-items: center;
            justify-content: center;
            padding: 16px;
            background: var(--bg-page);
            border: 1px solid var(--border);
            border-radius: 8px;
            margin-bottom: 14px;
        }
    </style>
</head>
<body>
    <div class="container">
        <!-- HEADER -->
        <div class="header">
            <div class="logo-group">
                <h1>AiVision</h1>
                <div class="lang-switch">
                    <button type="button" class="lang-btn" id="lang_ru" onclick="setLanguage('ru')">RU</button>
                    <button type="button" class="lang-btn" id="lang_en" onclick="setLanguage('en')">EN</button>
                </div>
            </div>
            <div class="header-actions">
                <span class="badge-core">AiVision Core</span>
                <form method="POST" action="/shutdown" style="margin: 0;" onsubmit="return confirmShutdown();">
                    <button type="submit" class="btn-shutdown" data-i18n="btn_shutdown">Выключить сервер</button>
                </form>
            </div>
        </div>

        {% with messages = get_flashed_messages() %}
            {% if messages %}
                {% for message in messages %}
                    <div class="alert">
                        {{ message }}
                    </div>
                {% endfor %}
            {% endif %}
        {% endwith %}

        <!-- PROFILE TOOLBAR -->
        <div class="profile-bar">
            <div class="profile-section">
                <label data-i18n="profile_label">Профиль:</label>
                <form method="POST" action="/profile/load" style="display: flex; gap: 8px; margin: 0;">
                    <select name="profile_name" class="profile-select">
                        {% for p in profiles %}
                            <option value="{{ p }}">{{ p }}</option>
                        {% endfor %}
                    </select>
                    <button type="submit" class="btn btn-secondary" data-i18n="btn_load">Загрузить</button>
                </form>
            </div>
            <div class="profile-section">
                <form method="POST" action="/profile/save_as" style="display: flex; gap: 8px; margin: 0;">
                    <input type="text" id="preset_input" name="new_profile_name" placeholder="Имя пресета" style="padding: 7px 12px; border-radius: 6px; background: var(--bg-inset); border: 1px solid var(--border); color: #fff; font-size: 0.88rem; width: 170px;">
                    <button type="submit" class="btn btn-secondary" data-i18n="btn_save_preset">Сохранить</button>
                </form>
            </div>
        </div>

        <!-- MAIN FORM -->
        <form method="POST" action="/save" id="mainForm">
            {% if essential.aim_yaw %}
                <input type="hidden" name="val_{{ essential.aim_yaw.line_idx }}" value="{{ essential.aim_yaw.val }}">
            {% endif %}
            {% if essential.aim_pitch %}
                <input type="hidden" name="val_{{ essential.aim_pitch.line_idx }}" value="{{ essential.aim_pitch.val }}">
            {% endif %}

            <!-- TABS -->
            <div class="tabs">
                <button type="button" class="tab-btn active" onclick="openTab(event, 'tab-sens')" data-i18n="tab_sens">Чувствительность</button>
                <button type="button" class="tab-btn" onclick="openTab(event, 'tab-speed')" data-i18n="tab_speed">Скорость и ассист</button>
                <button type="button" class="tab-btn" onclick="openTab(event, 'tab-wind')" data-i18n="tab_wind">Windmouse</button>
                <button type="button" class="tab-btn" onclick="openTab(event, 'tab-visuals')" data-i18n="tab_visuals">Оверлей и визуал</button>
                <button type="button" class="tab-btn" onclick="openTab(event, 'tab-dataset')" data-i18n="tab_dataset">Сбор датасета</button>
            </div>

            <!-- TAB 1: SENSITIVITY -->
            <div id="tab-sens" class="tab-pane active">
                <div class="card-grid">
                    <div class="card">
                        <div class="card-title" data-i18n="card_sens">Чувствительность мыши</div>

                        {% if essential.aim_sens %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_sens">Чувствительность</label>
                            <div class="slider-row">
                                <input type="range" id="range_aim_sens" min="0.05" max="5.0" step="0.01" value="{{ essential.aim_sens.val }}" oninput="syncDual('aim_sens', this.value)">
                                <input type="number" id="input_aim_sens" name="val_{{ essential.aim_sens.line_idx }}" step="0.01" value="{{ essential.aim_sens.val }}" oninput="syncDual('aim_sens', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        <div style="display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-top: 18px;">
                            {% if essential.aim_fov_x %}
                            <div class="field-group" style="margin-bottom: 0;">
                                <label class="field-label" data-i18n="field_fov_x">Зона FOV X</label>
                                <input type="number" name="val_{{ essential.aim_fov_x.line_idx }}" value="{{ essential.aim_fov_x.val }}" style="width: 100%; padding: 7px 10px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                            </div>
                            {% endif %}

                            {% if essential.aim_fov_y %}
                            <div class="field-group" style="margin-bottom: 0;">
                                <label class="field-label" data-i18n="field_fov_y">Зона FOV Y</label>
                                <input type="number" name="val_{{ essential.aim_fov_y.line_idx }}" value="{{ essential.aim_fov_y.val }}" style="width: 100%; padding: 7px 10px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                            </div>
                            {% endif %}
                        </div>
                    </div>

                    <div class="card">
                        <div class="card-title" data-i18n="card_offset">Точка прицеливания</div>

                        <div class="mannequin-container">
                            <svg id="mannequinSvg" width="220" height="150" viewBox="0 0 220 150">
                                <path d="M 60 150 C 65 110, 85 95, 110 95 C 135 95, 155 110, 160 150 Z" fill="#18181b" stroke="#27272a" stroke-width="1.5"/>
                                <rect x="98" y="70" width="24" height="28" rx="4" fill="#222226"/>
                                <ellipse cx="110" cy="50" rx="34" ry="42" fill="#18181b" stroke="#3f3f46" stroke-width="1.5"/>
                                <path d="M 90 48 Q 110 52 130 48" stroke="#27272a" stroke-width="1" fill="none"/>
                                <g id="targetCrosshair" transform="translate(110, 48)">
                                    <circle cx="0" cy="0" r="14" fill="none" stroke="#f43f5e" stroke-width="1.5" stroke-dasharray="3 3"/>
                                    <circle cx="0" cy="0" r="3" fill="#f43f5e"/>
                                    <line x1="-20" y1="0" x2="20" y2="0" stroke="#f43f5e" stroke-width="1.5"/>
                                    <line x1="0" y1="-20" x2="0" y2="20" stroke="#f43f5e" stroke-width="1.5"/>
                                </g>
                            </svg>
                        </div>
                        <div id="targetZoneName" style="text-align: center; font-size: 0.85rem; font-weight: 600; color: #ffffff; margin-bottom: 12px;">
                            Лоб / Глаза (Хедшот)
                        </div>

                        {% if essential.aim_head_y_offset %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_head_offset">Смещение головы (Head Y)</label>
                            <div class="slider-row">
                                <input type="range" id="range_head_y_offset" min="-0.10" max="0.40" step="0.01" value="{{ essential.aim_head_y_offset.val }}" oninput="updateHeadOffset(this.value)">
                                <input type="number" id="input_head_y_offset" name="val_{{ essential.aim_head_y_offset.line_idx }}" step="0.01" value="{{ essential.aim_head_y_offset.val }}" oninput="updateHeadOffset(this.value)">
                            </div>
                        </div>
                        {% endif %}
                    </div>
                </div>
            </div>

            <!-- TAB 2: SPEED ASSIST -->
            <div id="tab-speed" class="tab-pane">
                <div class="card" style="margin-bottom: 20px;">
                    <div class="card-title" data-i18n="card_speed">Скорость и ассист</div>

                    <div class="visual-container">
                        <canvas id="speedCanvas" width="800" height="260"></canvas>
                        <div class="visual-legend">
                            <div class="legend-item"><span class="legend-dot" style="background: #e4e4e7;"></span> <b id="leg_snap" style="color: #e4e4e7;">Snap: Захват цели</b></div>
                            <div class="legend-item"><span class="legend-dot" style="background: #d97706;"></span> <b id="leg_near" style="color: #d97706;">Near: Торможение у цели</b></div>
                            <div class="legend-item"><span class="legend-dot" style="background: #ffffff;"></span> <b id="leg_max" style="color: #ffffff;">Max: Рывок издалека</b></div>
                        </div>
                    </div>

                    <div class="card-grid" style="margin-top: 18px;">
                        {% if essential.speed_min_speed %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_min_speed">Мин. скорость (доводка)</label>
                            <div class="slider-row">
                                <input type="range" id="range_min_speed" min="0.01" max="0.5" step="0.01" value="{{ essential.speed_min_speed.val }}" oninput="updateSpeedParam('min_speed', this.value)">
                                <input type="number" id="input_min_speed" name="val_{{ essential.speed_min_speed.line_idx }}" step="0.01" value="{{ essential.speed_min_speed.val }}" oninput="updateSpeedParam('min_speed', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.speed_max_speed %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_max_speed">Макс. скорость (рывок)</label>
                            <div class="slider-row">
                                <input type="range" id="range_max_speed" min="0.05" max="1.5" step="0.01" value="{{ essential.speed_max_speed.val }}" oninput="updateSpeedParam('max_speed', this.value)">
                                <input type="number" id="input_max_speed" name="val_{{ essential.speed_max_speed.line_idx }}" step="0.01" value="{{ essential.speed_max_speed.val }}" oninput="updateSpeedParam('max_speed', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.speed_near_radius %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_near_radius">Радиус торможения (Near)</label>
                            <div class="slider-row">
                                <input type="range" id="range_near_radius" min="10" max="80" step="1" value="{{ essential.speed_near_radius.val }}" oninput="updateSpeedParam('near_radius', this.value)">
                                <input type="number" id="input_near_radius" name="val_{{ essential.speed_near_radius.line_idx }}" step="1" value="{{ essential.speed_near_radius.val }}" oninput="updateSpeedParam('near_radius', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.speed_snap_radius %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_snap_radius">Радиус захвата (Snap)</label>
                            <div class="slider-row">
                                <input type="range" id="range_snap_radius" min="1" max="15" step="0.5" value="{{ essential.speed_snap_radius.val }}" oninput="updateSpeedParam('snap_radius', this.value)">
                                <input type="number" id="input_snap_radius" name="val_{{ essential.speed_snap_radius.line_idx }}" step="0.5" value="{{ essential.speed_snap_radius.val }}" oninput="updateSpeedParam('snap_radius', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.speed_snap_boost %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_snap_boost">Множитель захвата (Boost)</label>
                            <div class="slider-row">
                                <input type="range" id="range_snap_boost" min="0.5" max="3.0" step="0.1" value="{{ essential.speed_snap_boost.val }}" oninput="updateSpeedParam('snap_boost', this.value)">
                                <input type="number" id="input_snap_boost" name="val_{{ essential.speed_snap_boost.line_idx }}" step="0.1" value="{{ essential.speed_snap_boost.val }}" oninput="updateSpeedParam('snap_boost', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.speed_exponent %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_exponent">Плавность кривой (Exponent)</label>
                            <div class="slider-row">
                                <input type="range" id="range_exponent" min="1.0" max="4.0" step="0.1" value="{{ essential.speed_exponent.val }}" oninput="updateSpeedParam('exponent', this.value)">
                                <input type="number" id="input_exponent" name="val_{{ essential.speed_exponent.line_idx }}" step="0.1" value="{{ essential.speed_exponent.val }}" oninput="updateSpeedParam('exponent', this.value)">
                            </div>
                        </div>
                        {% endif %}
                    </div>
                </div>
            </div>

            <!-- TAB 3: WINDMOUSE -->
            <div id="tab-wind" class="tab-pane">
                <div class="card" style="margin-bottom: 20px;">
                    <div class="card-title" data-i18n="card_wind">Биомеханика Windmouse</div>

                    <div class="info-callout" id="wind_info_text">
                        <b>Windmouse</b> — алгоритм кинематики, имитирующий физику движения человеческой руки. Вместо резкой машинной прямой он рассчитывает естественную траекторию с гравитационным притяжением к цели (<b>G</b>), физиологическим микро-дрожанием кисти (<b>W</b>), ограничением макс. шага (<b>M</b>) для исключения неестественных рывков и сопротивлением коврика (<b>D</b>).
                    </div>

                    <div class="visual-container">
                        <canvas id="windCanvas" width="800" height="240"></canvas>
                        <div class="visual-legend">
                            <div class="legend-item"><span class="legend-dot" style="background: #ffffff;"></span> <b id="leg_wind_path" style="color: #ffffff;">Траектория: Путь мыши к цели</b></div>
                            <div class="legend-item"><span class="legend-dot" style="background: #f43f5e;"></span> <b id="leg_wind_target" style="color: #f43f5e;">Цель: Голова противника</b></div>
                        </div>
                    </div>

                    <div class="card-grid" style="margin-top: 18px;">
                        {% if essential.wind_enabled %}
                        <div class="toggle-row" style="grid-column: 1 / -1; background: var(--bg-card-subtle); padding: 12px 18px; border-radius: 8px;">
                            <span class="toggle-title" data-i18n="opt_enable_wind">Включить физику Windmouse</span>
                            <label class="switch">
                                <input type="checkbox" id="check_wind_enabled" {% if essential.wind_enabled.val == '1' %}checked{% endif %} onchange="syncToggle('val_{{ essential.wind_enabled.line_idx }}', this.checked)">
                                <span class="slider-switch"></span>
                            </label>
                            <input type="hidden" id="val_{{ essential.wind_enabled.line_idx }}" name="val_{{ essential.wind_enabled.line_idx }}" value="{{ essential.wind_enabled.val }}">
                        </div>
                        {% endif %}

                        {% if essential.wind_wind_G %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_wind_g">Тяга к цели (Gravity, G)</label>
                            <div class="slider-row">
                                <input type="range" id="range_wind_G" min="2" max="25" step="0.5" value="{{ essential.wind_wind_G.val }}" oninput="updateWindParam('wind_G', this.value)">
                                <input type="number" id="input_wind_G" name="val_{{ essential.wind_wind_G.line_idx }}" step="0.5" value="{{ essential.wind_wind_G.val }}" oninput="updateWindParam('wind_G', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.wind_wind_W %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_wind_w">Дрожание руки (Wind, W)</label>
                            <div class="slider-row">
                                <input type="range" id="range_wind_W" min="1" max="20" step="0.5" value="{{ essential.wind_wind_W.val }}" oninput="updateWindParam('wind_W', this.value)">
                                <input type="number" id="input_wind_W" name="val_{{ essential.wind_wind_W.line_idx }}" step="0.5" value="{{ essential.wind_wind_W.val }}" oninput="updateWindParam('wind_W', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.wind_wind_D %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_wind_d">Трение / Тормоз (Damping, D)</label>
                            <div class="slider-row">
                                <input type="range" id="range_wind_D" min="2" max="25" step="0.5" value="{{ essential.wind_wind_D.val }}" oninput="updateWindParam('wind_D', this.value)">
                                <input type="number" id="input_wind_D" name="val_{{ essential.wind_wind_D.line_idx }}" step="0.5" value="{{ essential.wind_wind_D.val }}" oninput="updateWindParam('wind_D', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.wind_wind_M %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_wind_m">Макс. шаг (Max Step, M)</label>
                            <div class="slider-row">
                                <input type="range" id="range_wind_M" min="2" max="25" step="0.5" value="{{ essential.wind_wind_M.val }}" oninput="updateWindParam('wind_M', this.value)">
                                <input type="number" id="input_wind_M" name="val_{{ essential.wind_wind_M.line_idx }}" step="0.5" value="{{ essential.wind_wind_M.val }}" oninput="updateWindParam('wind_M', this.value)">
                            </div>
                        </div>
                        {% endif %}
                    </div>
                </div>
            </div>

            <!-- TAB 4: VISUALS -->
            <div id="tab-visuals" class="tab-pane">
                <div class="card-grid">
                    <div class="card">
                        <div class="card-title" data-i18n="card_overlay">Оверлей экрана</div>

                        {% if essential.vis_draw_boxes %}
                        <div class="toggle-row">
                            <span class="toggle-title" data-i18n="opt_boxes">Рамки вокруг целей (Boxes)</span>
                            <label class="switch">
                                <input type="checkbox" {% if essential.vis_draw_boxes.val == '1' %}checked{% endif %} onchange="syncToggle('val_{{ essential.vis_draw_boxes.line_idx }}', this.checked)">
                                <span class="slider-switch"></span>
                            </label>
                            <input type="hidden" id="val_{{ essential.vis_draw_boxes.line_idx }}" name="val_{{ essential.vis_draw_boxes.line_idx }}" value="{{ essential.vis_draw_boxes.val }}">
                        </div>
                        {% endif %}

                        {% if essential.vis_draw_circle %}
                        <div class="toggle-row">
                            <span class="toggle-title" data-i18n="opt_fov">Круг зоны захвата (FOV Circle)</span>
                            <label class="switch">
                                <input type="checkbox" {% if essential.vis_draw_circle.val == '1' %}checked{% endif %} onchange="syncToggle('val_{{ essential.vis_draw_circle.line_idx }}', this.checked)">
                                <span class="slider-switch"></span>
                            </label>
                            <input type="hidden" id="val_{{ essential.vis_draw_circle.line_idx }}" name="val_{{ essential.vis_draw_circle.line_idx }}" value="{{ essential.vis_draw_circle.val }}">
                        </div>
                        {% endif %}

                        {% if essential.vis_show_correction %}
                        <div class="toggle-row">
                            <span class="toggle-title" data-i18n="opt_correction">Демонстрация коррекции (Ball)</span>
                            <label class="switch">
                                <input type="checkbox" {% if essential.vis_show_correction.val == '1' %}checked{% endif %} onchange="syncToggle('val_{{ essential.vis_show_correction.line_idx }}', this.checked)">
                                <span class="slider-switch"></span>
                            </label>
                            <input type="hidden" id="val_{{ essential.vis_show_correction.line_idx }}" name="val_{{ essential.vis_show_correction.line_idx }}" value="{{ essential.vis_show_correction.val }}">
                        </div>
                        {% endif %}

                        {% if essential.vis_draw_future %}
                        <div class="toggle-row">
                            <span class="toggle-title" data-i18n="opt_future">Траектория упреждения (Trail)</span>
                            <label class="switch">
                                <input type="checkbox" {% if essential.vis_draw_future.val == '1' %}checked{% endif %} onchange="syncToggle('val_{{ essential.vis_draw_future.line_idx }}', this.checked)">
                                <span class="slider-switch"></span>
                            </label>
                            <input type="hidden" id="val_{{ essential.vis_draw_future.line_idx }}" name="val_{{ essential.vis_draw_future.line_idx }}" value="{{ essential.vis_draw_future.val }}">
                        </div>
                        {% endif %}
                    </div>

                    <div class="card">
                        <div class="card-title" data-i18n="card_vision">Детектор компьютерного зрения</div>

                        {% if essential.vision_confidence_threshold %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_conf">Порог уверенности ИИ</label>
                            <div class="slider-row">
                                <input type="range" id="range_conf" min="0.01" max="0.8" step="0.01" value="{{ essential.vision_confidence_threshold.val }}" oninput="syncDual('conf', this.value)">
                                <input type="number" id="input_conf" name="val_{{ essential.vision_confidence_threshold.line_idx }}" step="0.01" min="0.01" max="0.9" value="{{ essential.vision_confidence_threshold.val }}" oninput="syncDual('conf', this.value)">
                            </div>
                        </div>
                        {% endif %}

                        {% if essential.vision_detection_resolution %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_res">Разрешение захвата</label>
                            <select id="select_res" name="val_{{ essential.vision_detection_resolution.line_idx }}" style="width: 100%; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                                <option value="160" {% if essential.vision_detection_resolution.val == '160' %}selected{% endif %}>160 px (Fast)</option>
                                <option value="320" {% if essential.vision_detection_resolution.val == '320' %}selected{% endif %}>320 px (Balanced)</option>
                                <option value="640" {% if essential.vision_detection_resolution.val == '640' %}selected{% endif %}>640 px (Long Range)</option>
                            </select>
                        </div>
                        {% endif %}

                        {% if essential.vis_overlay_fps %}
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_fps">Ограничение FPS оверлея</label>
                            <input type="number" name="val_{{ essential.vis_overlay_fps.line_idx }}" value="{{ essential.vis_overlay_fps.val }}" style="width: 100%; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                        </div>
                        {% endif %}
                    </div>
                </div>
            </div>

            <!-- TAB 5: DATASET -->
            <div id="tab-dataset" class="tab-pane">
                <div class="card">
                    <div class="card-title" data-i18n="card_dataset">Сбор датасета и авторазметка</div>

                    {% if essential.data_enabled %}
                    <div class="toggle-row" style="background: var(--bg-card-subtle); padding: 14px 18px; border-radius: 8px; margin-bottom: 18px; border: 1px solid var(--border);">
                        <span class="toggle-title" style="font-weight: 600; font-size: 0.95rem;" data-i18n="opt_enable_recording">Включить запись снимков экрана</span>
                        <label class="switch">
                            <input type="checkbox" {% if essential.data_enabled.val == '1' %}checked{% endif %} onchange="syncToggle('val_{{ essential.data_enabled.line_idx }}', this.checked)">
                            <span class="slider-switch"></span>
                        </label>
                        <input type="hidden" id="val_{{ essential.data_enabled.line_idx }}" name="val_{{ essential.data_enabled.line_idx }}" value="{{ essential.data_enabled.val }}">
                    </div>
                    {% endif %}

                    {% if essential.data_collect_output_dir %}
                    <div class="field-group">
                        <label class="field-label" data-i18n="field_out_dir">Папка сохранения</label>
                        <div style="display: flex; gap: 8px;">
                            <input type="text" id="collect_dir_input" name="val_{{ essential.data_collect_output_dir.line_idx }}" value="{{ essential.data_collect_output_dir.val }}" placeholder="Не выбрана (нажмите Обзор...)" style="flex: 1; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff; font-size: 0.9rem;">
                            <button type="button" class="btn btn-primary" onclick="browseFolder('collect_dir_input')" data-i18n="btn_browse">Обзор...</button>
                            <button type="button" class="btn btn-secondary" onclick="document.getElementById('collect_dir_input').value=''" data-i18n="btn_clear">Очистить</button>
                        </div>
                    </div>
                    {% endif %}

                    <div style="display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 16px; margin-top: 16px;">
                        {% if essential.data_auto_label_data %}
                        <div class="toggle-row" style="background: var(--bg-card-subtle); padding: 12px 16px; border-radius: 8px;">
                            <span class="toggle-title" data-i18n="opt_autolabel">Авторазметка YOLO (.txt)</span>
                            <label class="switch">
                                <input type="checkbox" {% if essential.data_auto_label_data.val == '1' %}checked{% endif %} onchange="syncToggle('val_{{ essential.data_auto_label_data.line_idx }}', this.checked)">
                                <span class="slider-switch"></span>
                            </label>
                            <input type="hidden" id="val_{{ essential.data_auto_label_data.line_idx }}" name="val_{{ essential.data_auto_label_data.line_idx }}" value="{{ essential.data_auto_label_data.val }}">
                        </div>
                        {% endif %}

                        {% if essential.data_collect_only_when_aimbot_running %}
                        <div class="toggle-row" style="background: var(--bg-card-subtle); padding: 12px 16px; border-radius: 8px;">
                            <span class="toggle-title" data-i18n="opt_record_fire">Запись только при стрельбе</span>
                            <label class="switch">
                                <input type="checkbox" {% if essential.data_collect_only_when_aimbot_running.val == '1' %}checked{% endif %} onchange="syncToggle('val_{{ essential.data_collect_only_when_aimbot_running.line_idx }}', this.checked)">
                                <span class="slider-switch"></span>
                            </label>
                            <input type="hidden" id="val_{{ essential.data_collect_only_when_aimbot_running.line_idx }}" name="val_{{ essential.data_collect_only_when_aimbot_running.line_idx }}" value="{{ essential.data_collect_only_when_aimbot_running.val }}">
                        </div>
                        {% endif %}

                        {% if essential.data_collect_save_every_n_frames %}
                        <div class="field-group" style="background: var(--bg-card-subtle); padding: 12px 16px; border-radius: 8px; margin-bottom: 0;">
                            <label class="field-label" data-i18n="field_interval">Интервал записи (каждый N-й кадр)</label>
                            <input type="number" name="val_{{ essential.data_collect_save_every_n_frames.line_idx }}" value="{{ essential.data_collect_save_every_n_frames.val }}" style="width: 100%; padding: 6px 10px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                        </div>
                        {% endif %}
                    </div>
                </div>
            </div>

            <!-- STICKY BOTTOM ACTION BAR -->
            <div class="save-bar">
                <div class="save-hint" data-i18n="save_hint">
                    После сохранения нажмите <b>F4</b> на клавиатуре для горячего обновления в игре!
                </div>
                <button type="submit" class="btn btn-success" style="padding: 10px 24px; font-size: 0.95rem;" data-i18n="btn_save_game">
                    Сохранить в игру
                </button>
            </div>
        </form>
    </div>

    <!-- SCRIPTS -->
    <script>
        const TRANSLATIONS = {
            ru: {
                btn_shutdown: "Выключить сервер",
                profile_label: "Профиль:",
                btn_load: "Загрузить",
                btn_save_preset: "Сохранить",
                preset_placeholder: "Имя пресета",
                tab_sens: "Чувствительность",
                tab_speed: "Скорость и ассист",
                tab_wind: "Windmouse",
                tab_visuals: "Оверлей и визуал",
                tab_dataset: "Сбор датасета",
                card_sens: "Чувствительность мыши",
                field_sens: "Чувствительность",
                field_fov_x: "Зона FOV X",
                field_fov_y: "Зона FOV Y",
                card_offset: "Точка прицеливания",
                field_head_offset: "Смещение головы (Head Y)",
                card_speed: "Скорость и ассист",
                leg_snap: "Snap: Захват цели",
                leg_near: "Near: Торможение у цели",
                leg_max: "Max: Рывок издалека",
                field_min_speed: "Мин. скорость (доводка)",
                field_max_speed: "Макс. скорость (рывок)",
                field_near_radius: "Радиус торможения (Near)",
                field_snap_radius: "Радиус захвата (Snap)",
                field_snap_boost: "Множитель захвата (Boost)",
                field_exponent: "Плавность кривой (Exponent)",
                card_wind: "Биомеханика Windmouse",
                wind_info_html: "<b>Windmouse</b> — алгоритм кинематики, имитирующий физику движения человеческой руки. Вместо резкой машинной прямой он рассчитывает естественную траекторию с гравитационным притяжением к цели (<b>G</b>), физиологическим микро-дрожанием кисти (<b>W</b>), ограничением макс. шага (<b>M</b>) для исключения неестественных рывков и сопротивлением коврика (<b>D</b>).",
                leg_wind_path: "Траектория: Путь мыши к цели",
                leg_wind_target: "Цель: Голова противника",
                canvas_crosshair: "Прицел",
                canvas_target: "Голова цели",
                opt_enable_wind: "Включить физику Windmouse",
                field_wind_g: "Тяга к цели (Gravity, G)",
                field_wind_w: "Дрожание руки (Wind, W)",
                field_wind_d: "Трение / Тормоз (Damping, D)",
                field_wind_m: "Макс. шаг (Max Step, M)",
                card_overlay: "Оверлей экрана",
                opt_boxes: "Рамки вокруг целей (Boxes)",
                opt_fov: "Круг зоны захвата (FOV Circle)",
                opt_correction: "Демонстрация коррекции (Ball)",
                opt_future: "Траектория упреждения (Trail)",
                card_vision: "Детектор компьютерного зрения",
                field_conf: "Порог уверенности ИИ",
                field_res: "Разрешение захвата",
                field_fps: "Ограничение FPS оверлея",
                card_dataset: "Сбор датасета и авторазметка",
                opt_enable_recording: "Включить запись снимков экрана",
                field_out_dir: "Папка сохранения",
                btn_browse: "Обзор...",
                btn_clear: "Очистить",
                opt_autolabel: "Авторазметка YOLO (.txt)",
                opt_record_fire: "Запись только при стрельбе",
                field_interval: "Интервал записи (каждый N-й кадр)",
                save_hint: "После сохранения нажмите <b>F4</b> на клавиатуре для горячего обновления в игре!",
                btn_save_game: "Сохранить в игру",
                confirm_shutdown: "Вы уверены, что хотите выключить веб-сервер AiVision?",
                zone_crown: "Макушка",
                zone_eyes: "Лоб / Глаза (Хедшот)",
                zone_chin: "Подбородок / Шея",
                zone_chest: "Верхняя часть груди"
            },
            en: {
                btn_shutdown: "Shutdown Server",
                profile_label: "Profile:",
                btn_load: "Load",
                btn_save_preset: "Save",
                preset_placeholder: "Preset name",
                tab_sens: "Sensitivity",
                tab_speed: "Speed Assist",
                tab_wind: "Windmouse",
                tab_visuals: "Visuals",
                tab_dataset: "Dataset",
                card_sens: "Mouse Sensitivity",
                field_sens: "Sensitivity",
                field_fov_x: "FOV X",
                field_fov_y: "FOV Y",
                card_offset: "Target Offset",
                field_head_offset: "Head Y Offset",
                card_speed: "Speed Assist",
                leg_snap: "Snap: Target Lock",
                leg_near: "Near: Deceleration",
                leg_max: "Max: Cruise Speed",
                field_min_speed: "Min Speed",
                field_max_speed: "Max Speed",
                field_near_radius: "Near Radius",
                field_snap_radius: "Snap Radius",
                field_snap_boost: "Snap Boost",
                field_exponent: "Smooth Exponent",
                card_wind: "Windmouse Kinematics",
                wind_info_html: "<b>Windmouse</b> is a kinematic algorithm simulating human hand biomechanics. Instead of mechanical straight lines, it generates natural curved trajectories powered by target gravity (<b>G</b>), physiological hand tremor/jitter (<b>W</b>), max step speed limit (<b>M</b>) preventing robotic flicks, and friction/damping (<b>D</b>).",
                leg_wind_path: "Trajectory: Path from crosshair to target",
                leg_wind_target: "Target: Enemy Head",
                canvas_crosshair: "Crosshair",
                canvas_target: "Target Head",
                opt_enable_wind: "Enable Windmouse",
                field_wind_g: "Target Gravity (G)",
                field_wind_w: "Hand Jitter / Wind (W)",
                field_wind_d: "Drag / Damping (D)",
                field_wind_m: "Max Step (M)",
                card_overlay: "In-Game Overlay",
                opt_boxes: "Bounding Boxes",
                opt_fov: "FOV Circle",
                opt_correction: "Correction Demo",
                opt_future: "Prediction Trail",
                card_vision: "Vision Engine",
                field_conf: "AI Confidence",
                field_res: "Resolution",
                field_fps: "Overlay FPS Limit",
                card_dataset: "Dataset Recording",
                opt_enable_recording: "Enable Screenshot Recording",
                field_out_dir: "Output Directory",
                btn_browse: "Browse...",
                btn_clear: "Clear",
                opt_autolabel: "YOLO Auto-labeling (.txt)",
                opt_record_fire: "Record on Fire Only",
                field_interval: "Save Every Nth Frame",
                save_hint: "After saving, press <b>F4</b> in-game for instant hot-reload!",
                btn_save_game: "Save Settings",
                confirm_shutdown: "Are you sure you want to shut down the AiVision server?",
                zone_crown: "Crown",
                zone_eyes: "Head (Eyes - Headshot)",
                zone_chin: "Chin / Neck",
                zone_chest: "Upper Chest"
            }
        };

        let currentLang = 'ru';

        function setLanguage(lang) {
            currentLang = lang;
            localStorage.setItem('aivision_lang', lang);

            document.getElementById('lang_ru')?.classList.toggle('active', lang === 'ru');
            document.getElementById('lang_en')?.classList.toggle('active', lang === 'en');

            const t = TRANSLATIONS[lang] || TRANSLATIONS.ru;

            document.querySelectorAll('[data-i18n]').forEach(el => {
                const key = el.getAttribute('data-i18n');
                if (t[key]) {
                    el.innerHTML = t[key];
                }
            });

            const presetInput = document.getElementById('preset_input');
            if (presetInput) presetInput.placeholder = t.preset_placeholder;

            const windInfo = document.getElementById('wind_info_text');
            if (windInfo) windInfo.innerHTML = t.wind_info_html;

            const legSnap = document.getElementById('leg_snap');
            if (legSnap) legSnap.innerText = t.leg_snap;
            const legNear = document.getElementById('leg_near');
            if (legNear) legNear.innerText = t.leg_near;
            const legMax = document.getElementById('leg_max');
            if (legMax) legMax.innerText = t.leg_max;

            const legWindPath = document.getElementById('leg_wind_path');
            if (legWindPath) legWindPath.innerText = t.leg_wind_path;
            const legWindTarget = document.getElementById('leg_wind_target');
            if (legWindTarget) legWindTarget.innerText = t.leg_wind_target;

            const headOffsetEl = document.getElementById('input_head_y_offset');
            if (headOffsetEl) updateHeadOffset(headOffsetEl.value);

            drawSpeedCurve();
            drawWindMouse();
        }

        function confirmShutdown() {
            const t = TRANSLATIONS[currentLang] || TRANSLATIONS.ru;
            return confirm(t.confirm_shutdown);
        }

        function openTab(evt, tabId) {
            const panes = document.getElementsByClassName("tab-pane");
            for (let i = 0; i < panes.length; i++) panes[i].classList.remove("active");
            const btns = document.getElementsByClassName("tab-btn");
            for (let i = 0; i < btns.length; i++) btns[i].classList.remove("active");
            document.getElementById(tabId).classList.add("active");
            evt.currentTarget.classList.add("active");

            if (tabId === 'tab-speed') setTimeout(drawSpeedCurve, 20);
            if (tabId === 'tab-wind') setTimeout(drawWindMouse, 20);
        }

        function syncDual(key, val) {
            const range = document.getElementById('range_' + key);
            const input = document.getElementById('input_' + key);
            if (range) range.value = val;
            if (input) input.value = val;
        }

        function syncToggle(hiddenId, checked) {
            const el = document.getElementById(hiddenId);
            if (el) el.value = checked ? "1" : "0";
        }

        function updateHeadOffset(val) {
            syncDual('head_y_offset', val);
            const fval = parseFloat(val) || 0.1;
            const yPixel = 48 + fval * 90;
            const crosshair = document.getElementById('targetCrosshair');
            if (crosshair) crosshair.setAttribute('transform', `translate(110, ${yPixel})`);

            const t = TRANSLATIONS[currentLang] || TRANSLATIONS.ru;
            const zoneName = document.getElementById('targetZoneName');
            if (zoneName) {
                if (fval < 0.05) zoneName.innerText = t.zone_crown;
                else if (fval <= 0.15) zoneName.innerText = t.zone_eyes;
                else if (fval <= 0.25) zoneName.innerText = t.zone_chin;
                else zoneName.innerText = t.zone_chest;
            }
        }

        /* SPEED CURVE VISUALIZER */
        function updateSpeedParam(key, val) {
            syncDual(key, val);
            drawSpeedCurve();
        }

        function drawSpeedCurve() {
            const canvas = document.getElementById('speedCanvas');
            if (!canvas) return;
            const ctx = canvas.getContext('2d');
            const w = canvas.width;
            const h = canvas.height;
            ctx.clearRect(0, 0, w, h);

            const minSpeed = parseFloat(document.getElementById('input_min_speed')?.value) || 0.08;
            const maxSpeed = parseFloat(document.getElementById('input_max_speed')?.value) || 0.3;
            const nearRadius = parseFloat(document.getElementById('input_near_radius')?.value) || 25;
            const snapRadius = parseFloat(document.getElementById('input_snap_radius')?.value) || 4;
            const snapBoost = parseFloat(document.getElementById('input_snap_boost')?.value) || 1.0;
            const exponent = parseFloat(document.getElementById('input_exponent')?.value) || 2.0;

            const padLeft = 60, padRight = 30, padTop = 30, padBottom = 40;
            const plotW = w - padLeft - padRight;
            const plotH = h - padTop - padBottom;

            const maxDistX = 70;
            const maxYVal = Math.max(maxSpeed * 1.3, 0.5);

            function toX(dist) { return padLeft + (dist / maxDistX) * plotW; }
            function toY(speed) { return padTop + plotH - (speed / maxYVal) * plotH; }

            ctx.strokeStyle = 'rgba(255, 255, 255, 0.05)';
            ctx.lineWidth = 1;
            for (let d = 0; d <= maxDistX; d += 10) {
                const x = toX(d);
                ctx.beginPath(); ctx.moveTo(x, padTop); ctx.lineTo(x, padTop + plotH); ctx.stroke();
                ctx.fillStyle = '#71717a'; ctx.font = '10px monospace'; ctx.fillText(d + 'px', x - 10, padTop + plotH + 18);
            }

            const snapX = toX(Math.min(snapRadius, maxDistX));
            ctx.fillStyle = 'rgba(255, 255, 255, 0.04)';
            ctx.fillRect(padLeft, padTop, snapX - padLeft, plotH);

            const nearX = toX(Math.min(nearRadius, maxDistX));
            ctx.fillStyle = 'rgba(217, 119, 6, 0.06)';
            ctx.fillRect(snapX, padTop, nearX - snapX, plotH);

            ctx.strokeStyle = '#ffffff';
            ctx.lineWidth = 2.5;
            ctx.shadowColor = 'rgba(255, 255, 255, 0.35)';
            ctx.shadowBlur = 6;
            ctx.beginPath();
            for (let px = 0; px <= plotW; px++) {
                const dist = (px / plotW) * maxDistX;
                let spd = maxSpeed;
                if (dist < snapRadius) {
                    spd = Math.min(snapBoost * minSpeed, maxYVal);
                } else if (dist < nearRadius) {
                    const ratio = (dist - snapRadius) / Math.max(nearRadius - snapRadius, 0.001);
                    spd = minSpeed + (maxSpeed - minSpeed) * Math.pow(ratio, exponent);
                }
                const x = padLeft + px;
                const y = toY(spd);
                if (px === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
            }
            ctx.stroke();
            ctx.shadowBlur = 0;

            const isRu = (currentLang === 'ru');
            ctx.fillStyle = '#e4e4e7'; ctx.font = '11px sans-serif';
            ctx.fillText((isRu ? 'Snap (' : 'Snap (') + snapRadius + 'px)', padLeft + 6, padTop + 20);

            ctx.fillStyle = '#d97706';
            ctx.fillText((isRu ? 'Near (' : 'Near (') + nearRadius + 'px)', snapX + 6, padTop + 40);

            ctx.fillStyle = '#ffffff';
            ctx.fillText((isRu ? 'Max (' : 'Max Speed (') + maxSpeed + ')', nearX + 10, toY(maxSpeed) - 8);
        }

        /* WINDMOUSE SIMULATOR */
        function updateWindParam(key, val) {
            syncDual(key, val);
            drawWindMouse();
        }

        let windPoints = [];

        function pseudoRandom(seed) {
            let s = seed % 2147483647;
            if (s <= 0) s += 2147483646;
            return function() {
                s = (s * 16807) % 2147483647;
                return (s - 1) / 2147483646;
            };
        }

        function computeWindPath(seed = 1337) {
            const G = parseFloat(document.getElementById('input_wind_G')?.value) || 14;
            const W = parseFloat(document.getElementById('input_wind_W')?.value) || 8;
            const D = parseFloat(document.getElementById('input_wind_D')?.value) || 11;
            const M = parseFloat(document.getElementById('input_wind_M')?.value) || 10;

            const startX = 80, startY = 170;
            const targetX = 720, targetY = 70;

            let curX = startX, curY = startY;
            let vx = 0, vy = 0;
            let wx = 0, wy = 0;

            const rng = pseudoRandom(seed);
            const pts = [{x: curX, y: curY}];
            for (let step = 0; step < 260; step++) {
                const dx = targetX - curX;
                const dy = targetY - curY;
                const dist = Math.hypot(dx, dy);
                if (dist < 4) break;

                wx = wx / Math.sqrt(3) + (rng() - 0.5) * W * Math.sqrt(5);
                wy = wy / Math.sqrt(3) + (rng() - 0.5) * W * Math.sqrt(5);

                vx += wx + (G * dx) / dist;
                vy += wy + (G * dy) / dist;

                const v = Math.hypot(vx, vy);
                const maxStep = Math.max(M, 2);
                if (v > maxStep) { vx = (vx / v) * maxStep; vy = (vy / v) * maxStep; }

                vx -= (D * vx) / 100;
                vy -= (D * vy) / 100;

                curX += vx;
                curY += vy;
                pts.push({x: curX, y: curY});
            }
            pts.push({x: targetX, y: targetY});
            return pts;
        }

        function drawWindMouse() {
            const canvas = document.getElementById('windCanvas');
            if (!canvas) return;
            const ctx = canvas.getContext('2d');
            const w = canvas.width;
            const h = canvas.height;
            ctx.clearRect(0, 0, w, h);

            ctx.strokeStyle = 'rgba(255, 255, 255, 0.03)';
            ctx.lineWidth = 1;
            for (let x = 0; x < w; x += 40) { ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h); ctx.stroke(); }
            for (let y = 0; y < h; y += 40) { ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke(); }

            const startX = 80, startY = 170;
            const targetX = 720, targetY = 70;

            const t = TRANSLATIONS[currentLang] || TRANSLATIONS.ru;

            // Target head reticle: precision Leica ruby red
            ctx.strokeStyle = '#f43f5e'; ctx.lineWidth = 1.5;
            ctx.beginPath(); ctx.arc(targetX, targetY, 18, 0, Math.PI * 2); ctx.stroke();
            ctx.beginPath(); ctx.arc(targetX, targetY, 4, 0, Math.PI * 2); ctx.stroke();
            ctx.fillStyle = 'rgba(244, 63, 94, 0.12)'; ctx.fill();
            ctx.fillStyle = '#f43f5e'; ctx.font = '11px sans-serif'; ctx.fillText(t.canvas_target, targetX - 42, targetY - 26);

            // Crosshair start: precision steel
            ctx.strokeStyle = '#71717a'; ctx.lineWidth = 1.5;
            ctx.strokeRect(startX - 8, startY - 8, 16, 16);
            ctx.fillStyle = '#a1a1aa'; ctx.font = '11px sans-serif'; ctx.fillText(t.canvas_crosshair, startX - 25, startY + 26);

            // Trajectory curve: glowing platinum line
            windPoints = computeWindPath();
            ctx.strokeStyle = '#ffffff';
            ctx.lineWidth = 2.5;
            ctx.shadowColor = 'rgba(255, 255, 255, 0.4)';
            ctx.shadowBlur = 6;
            ctx.beginPath();
            windPoints.forEach((p, idx) => {
                if (idx === 0) ctx.moveTo(p.x, p.y); else ctx.lineTo(p.x, p.y);
            });
            ctx.stroke();
            ctx.shadowBlur = 0;
        }

        /* FOLDER BROWSER */
        async function browseFolder(inputId) {
            try {
                const res = await fetch('/api/browse_folder', { method: 'POST' });
                const data = await res.json();
                if (data.folder) {
                    document.getElementById(inputId).value = data.folder;
                }
            } catch (err) {
                console.error(err);
            }
        }

        document.addEventListener('DOMContentLoaded', () => {
            const savedLang = localStorage.getItem('aivision_lang') || 'ru';
            setLanguage(savedLang);
        });
    </script>
</body>
</html>
"""

@app.route("/")
def index():
    lines, entries = parse_node_graphs()
    if lines is None:
        return f"<h3>Файл {CONFIG_FILE} не найден!</h3>"

    essential = extract_parameters(entries)
    profiles = get_profiles_list()

    return render_template_string(
        HTML_TEMPLATE,
        essential=essential,
        profiles=profiles
    )

@app.route("/profile/load", methods=["POST"])
def profile_load():
    name = request.form.get("profile_name", "").strip()
    if not name:
        return redirect("/")
    src = os.path.join(PROFILES_DIR, f"{name}.ini")
    if os.path.exists(src):
        try:
            shutil.copyfile(src, CONFIG_FILE)
            send_f4_hotkey()
            flash(f"Профиль «{name}» успешно загружен! / Profile «{name}» loaded!")
        except Exception as ex:
            flash(f"Ошибка загрузки профиля: {ex}")
    return redirect("/")

@app.route("/profile/save_as", methods=["POST"])
def profile_save_as():
    name = request.form.get("new_profile_name", "").strip()
    name = re.sub(r'[^\w\s\-\.]', '', name).strip()
    if not name:
        flash("Укажите имя пресета! / Specify preset name!")
        return redirect("/")
    dest = os.path.join(PROFILES_DIR, f"{name}.ini")
    if os.path.exists(CONFIG_FILE):
        try:
            shutil.copyfile(CONFIG_FILE, dest)
            flash(f"Профиль «{name}» сохранен! / Profile «{name}» saved!")
        except Exception as ex:
            flash(f"Ошибка сохранения профиля: {ex}")
    return redirect("/")

@app.route("/shutdown", methods=["POST"])
def shutdown():
    def stop():
        import time
        time.sleep(0.5)
        os._exit(0)
    threading.Thread(target=stop).start()
    return """
    <!DOCTYPE html>
    <html lang="ru">
    <head>
        <meta charset="UTF-8">
        <title>AiVision</title>
        <style>
            body { background: #09090b; color: #ffffff; font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; display: flex; align-items: center; justify-content: center; height: 100vh; margin: 0; text-align: center; }
            .card { background: #121215; padding: 36px 48px; border-radius: 12px; border: 1px solid #222226; box-shadow: 0 10px 30px rgba(0, 0, 0, 0.8); }
            h2 { color: #f43f5e; margin-top: 0; font-size: 1.3rem; }
            p { color: #a1a1aa; font-size: 0.95rem; }
        </style>
    </head>
    <body>
        <div class="card">
            <h2>Сервер выключен / Server Stopped</h2>
            <p>Процесс сервера остановлен, память освобождена.</p>
            <p style="font-size: 0.9rem; color: #64748b;">Эту вкладку можно закрыть / You can close this tab.</p>
        </div>
    </body>
    </html>
    """

@app.route("/api/browse_folder", methods=["POST"])
def browse_folder():
    try:
        script = os.path.join(SCRIPT_DIR, "choose_folder.py")
        res = subprocess.run(
            [sys.executable, script],
            capture_output=True,
            text=True,
            timeout=60
        )
        if res.returncode == 0:
            folder = res.stdout.strip()
            return jsonify({"folder": folder if folder else ""})
        else:
            return jsonify({"folder": "", "error": res.stderr.strip()}), 500
    except Exception as e:
        return jsonify({"folder": "", "error": str(e)}), 500

@app.route("/save", methods=["POST"])
def save():
    lines, entries = parse_node_graphs()
    if lines is None:
        return redirect("/")

    entry_map = {e["line_idx"]: e for e in entries}
    saved_collect_dir = None
    saved_collect_enabled = None

    for form_key, form_val in request.form.items():
        if form_key.startswith("val_"):
            line_idx = int(form_key[4:])
            if line_idx in entry_map:
                e = entry_map[line_idx]
                val = form_val.strip()
                if e["type"] == "PARAM":
                    if e["key"] in ("min_speed", "max_speed"):
                        try:
                            fval = float(val)
                            if fval < 0.01:
                                fval = 0.01
                            val = f"{fval:g}"
                        except ValueError:
                            pass
                    lines[line_idx] = f'PARAM "{e["key"]}" {val}\\n'
                    if e["key"] == "enabled" and e["page"] == "Vision" and e["node"] == "30":
                        saved_collect_enabled = (val == "1")
                elif e["type"] == "TEXT":
                    if "\\\\" in val:
                        val = val.replace("\\\\", "/")
                    lines[line_idx] = f'TEXT "{e["key"]}" "{val}"\\n'
                    if e["key"] == "collect_output_dir":
                        saved_collect_dir = val

    with open(CONFIG_FILE, "w", encoding="utf-8") as f:
        f.writelines(lines)

    if (saved_collect_dir is not None or saved_collect_enabled is not None) and os.path.exists(CONFIG_INI_FILE):
        try:
            with open(CONFIG_INI_FILE, "r", encoding="utf-8") as f:
                ini_content = f.read()
            if saved_collect_dir is not None:
                ini_content = re.sub(
                    r'collect_output_dir\s*=.*',
                    f'collect_output_dir = {saved_collect_dir}',
                    ini_content
                )
            if saved_collect_enabled is not None:
                ini_content = re.sub(
                    r'collect_data_while_playing\s*=.*',
                    f'collect_data_while_playing = {"true" if saved_collect_enabled else "false"}',
                    ini_content
                )
            with open(CONFIG_INI_FILE, "w", encoding="utf-8") as f:
                f.write(ini_content)
        except Exception as ex:
            print(f"Не удалось обновить config.ini: {ex}")

    send_f4_hotkey()
    flash("Настройки сохранены и применены в игре (F4)! / Settings saved & applied (F4)!")
    return redirect("/")

if __name__ == "__main__":
    print(f"==================================================")
    print(f" Веб-конфигуратор AiVision запущен!")
    print(f" Откройте в браузере: http://127.0.0.1:5000")
    print(f"==================================================")
    app.run(host="0.0.0.0", port=5000, debug=False)
