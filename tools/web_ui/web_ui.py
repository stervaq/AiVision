import os
import re
import sys
import ctypes
import subprocess
import shutil
import threading
from flask import Flask, render_template_string, request, redirect, flash, jsonify

app = Flask(__name__)
app.secret_key = "sunone_aimbot_secret"

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
CONFIG_FILE = os.path.join(SCRIPT_DIR, "node_graphs.ini")
CONFIG_INI_FILE = os.path.join(SCRIPT_DIR, "config.ini")
PROFILES_DIR = os.path.join(SCRIPT_DIR, "profiles")
os.makedirs(PROFILES_DIR, exist_ok=True)

def get_profiles_list():
    if not os.path.exists(PROFILES_DIR):
        return []
    return [f[:-4] for f in sorted(os.listdir(PROFILES_DIR)) if f.endswith(".ini")]

PARAM_DESCRIPTIONS = {
    # AI & Capture
    "model_path": "Имя файла нейросети (должен лежать в папке models/)",
    "backend": "Бэкенд инференса (DML для AMD/Intel, TRT для NVIDIA)",
    "confidence_threshold": "Порог уверенности ИИ (0.001 - 0.5, ниже = чувствительнее)",
    "nms_threshold": "Подавление перекрывающихся рамок (NMS)",
    "max_detections": "Максимальное число распознаваемых врагов на кадр",
    "detection_resolution": "Разрешение зоны захвата (160, 320 или 640)",
    "capture_fps": "Частота кадров захвата экрана",
    "capture_method": "Метод захвата экрана (duplication_api, winrt и т.д.)",

    # Movement & Mouse
    "min_speed": "Минимальная скорость мыши (микродоводка у головы)",
    "max_speed": "Максимальная скорость мыши (рывок к далекой цели)",
    "snap_radius": "Радиус мгновенного захвата цели",
    "snap_boost": "Множитель ускорения при первичном захвате",
    "near_radius": "Зона замедления при приближении к цели",
    "exponent": "Степень плавности кривой ускорения",
    "max_distance": "Максимальная дистанция наведения (0 = без ограничений)",

    # WindMouse
    "wind_D": "Сила замедления / трения руки (WindMouse)",
    "wind_G": "Сила гравитации / притяжения к цели (WindMouse)",
    "wind_M": "Максимальный шаг случайного отклонения (WindMouse)",
    "wind_W": "Колебания ветра / дрожание руки (WindMouse)",

    # Prediction
    "draw_futurePositions": "Рисовать точку упреждения (1 = включено, 0 = выключено)",
    "prediction_futurePositions": "Число шагов предсказания траектории",
    "seconds": "Интервал прогнозирования в секундах",

    # Visual Overlay
    "game_overlay_enabled": "Включить прозрачный оверлей поверх игры (1/0)",
    "game_overlay_draw_boxes": "Рисовать рамки вокруг целей (1/0)",
    "game_overlay_draw_circle_fov": "Рисовать круг радиуса FOV (1/0)",
    "game_overlay_draw_future": "Рисовать траекторию упреждения (1/0)",
    "game_overlay_show_target_correction": "Показывать бегающий желтый шар-симулятор (1/0)",
    "game_overlay_box_thickness": "Толщина линий рамок в пикселях",
    "game_overlay_max_fps": "Ограничение FPS оверлея",

    # Dataset Collection & Auto-labeling
    "collect_output_dir": "Папка для сохранения датасета (если поле пустое — запись отключена и ничего не сохраняется на диск)",
    "auto_label_data": "Создавать файлы разметки YOLO (.txt) с найденными целями (1 = включено, 0 = только картинки)",
    "auto_label_min_conf": "Минимальная уверенность детектора для записи бокса в разметку (например, 0.3)",
    "auto_label_max_boxes": "Максимальное число целей на один кадр (например, 20)",
    "collect_save_every_n_frames": "Интервал сохранения: писать каждый N-й кадр (15 = ~4 кадра/сек при 60 FPS)",
    "collect_jpeg_quality": "Качество сжатия JPEG (1 - 100)",
    "collect_only_when_aimbot_running": "Сохранять кадры только при зажатой кнопке аимбота (1 = да, 0 = всегда)",
    "collect_only_when_targets_present": "Сохранять только если в кадре обнаружен противник (1 = да, 0 = даже пустые)",
    "collect_cooldown_ms": "Задержка между снимками в миллисекундах (по умолчанию 500)",
    "auto_label_record_classes": "Фильтр классов через запятую (пусто = все найденные классы)",

    # Classes & Depth
    "class_id": "ID класса для прицеливания (0 = тело, 1 = голова)",
    "class_a": "ID первого класса (обычно 0 - тело)",
    "class_b": "ID второго класса (обычно 1 - голова)",
    "class_b_enabled": "Включить выбор второго класса (головы)",
    "depth_fps": "FPS работы нейросети глубины",
    "depth_mask_near_percent": "Отсечение дальних объектов (в процентах)",
    "depth_mask_expand": "Расширение маски глубины",
    "threshold": "Порог фильтрации",
    "enabled": "Состояние ноды (1 = активна, 0 = выключена)"
}

def identify_node(fields):
    """Определяет человекочитаемое назначение ноды по ее параметрам"""
    keys = {f["key"] for f in fields}
    if "collect_output_dir" in keys or "auto_label_data" in keys:
        return "📁 Сбор датасета и авто-разметка (Dataset Collector)"
    if "game_overlay_show_target_correction" in keys:
        return "🟡 Анимация симулятора (Скорость жёлтого шара)"
    if "model_path" in keys and "confidence_threshold" in keys:
        return "🎯 Детектор объектов (YOLO AI Model)"
    if "min_speed" in keys or "max_speed" in keys:
        return "⚡ Реальная скорость мыши в игре (Aim Movement)"
    if "wind_D" in keys or "wind_G" in keys:
        return "🌪️ Человечность и сглаживание (WindMouse)"
    if "draw_futurePositions" in keys or "prediction_futurePositions" in keys:
        return "🔮 Упреждение движения (Prediction)"
    if "game_overlay_draw_boxes" in keys or "game_overlay_enabled" in keys:
        return "👁️ Визуальный оверлей (Game Overlay)"
    if "depth_fps" in keys or "depth_mask_near_percent" in keys:
        return "📐 Оценка глубины 3D (Depth Estimation)"
    if "class_a" in keys or "class_b" in keys or "class_id" in keys:
        return "🎯 Фильтр хитбоксов и классов (Head/Body)"
    if "detection_resolution" in keys or "capture_fps" in keys:
        return "🖥️ Захват экрана (Screen Capture)"
    if "fov_x" in keys or "fov_y" in keys:
        return "📐 Угол обзора игры (FOV Config)"
    if "kalman_enabled" in keys or "kalman_max_velocity" in keys:
        return "📊 Фильтр Калмана (Kalman Tracking)"
    return None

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
    current_node = "Node 1"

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
            current_node = f"Блок #{m_node.group(1)}"
            continue

        m_param = param_re.match(line)
        if m_param:
            entries.append({
                "line_idx": idx,
                "type": "PARAM",
                "page": current_page,
                "node": current_node,
                "key": m_param.group(1),
                "val": m_param.group(2).strip(),
                "desc": PARAM_DESCRIPTIONS.get(m_param.group(1), "")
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
                "val": m_text.group(2).strip(),
                "desc": PARAM_DESCRIPTIONS.get(m_text.group(1), "")
            })
            continue

    return lines, entries

HTML_TEMPLATE = """
<!DOCTYPE html>
<html lang="ru">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>SunOne Aimbot 2 — Web Configurator</title>
    <style>
        :root {
            --bg: #0d1117;
            --card-bg: #161b22;
            --accent: #8b5cf6;
            --accent-hover: #7c3aed;
            --text: #f0f6fc;
            --text-muted: #8b949e;
            --border: #30363d;
            --success: #238636;
        }
        * { box-sizing: border-box; }
        body {
            font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif;
            background: var(--bg);
            color: var(--text);
            margin: 0;
            padding: 24px;
        }
        .container {
            max-width: 1060px;
            margin: 0 auto;
        }
        .header {
            display: flex;
            align-items: center;
            justify-content: space-between;
            margin-bottom: 24px;
            padding-bottom: 16px;
            border-bottom: 1px solid var(--border);
        }
        h1 { margin: 0; font-size: 1.5rem; color: #fff; }
        .badge {
            background: rgba(139, 92, 246, 0.2);
            color: #c4b5fd;
            border: 1px solid rgba(139, 92, 246, 0.4);
            padding: 4px 12px;
            border-radius: 9999px;
            font-size: 0.8rem;
            font-weight: 600;
        }
        .alert {
            background: rgba(35, 134, 54, 0.2);
            border: 1px solid var(--success);
            color: #7ee787;
            padding: 12px 16px;
            border-radius: 6px;
            margin-bottom: 20px;
            font-weight: 500;
        }
        .tabs {
            display: flex;
            gap: 8px;
            margin-bottom: 20px;
            border-bottom: 1px solid var(--border);
            padding-bottom: 8px;
            overflow-x: auto;
        }
        .tab-btn {
            background: transparent;
            border: none;
            color: var(--text-muted);
            padding: 10px 18px;
            border-radius: 6px;
            cursor: pointer;
            font-size: 0.95rem;
            font-weight: 600;
            transition: all 0.2s;
            white-space: nowrap;
        }
        .tab-btn:hover { background: rgba(255,255,255,0.05); color: #fff; }
        .tab-btn.active {
            background: var(--accent);
            color: #fff;
        }
        .tab-content { display: none; }
        .tab-content.active { display: block; }
        .card {
            background: var(--card-bg);
            border: 1px solid var(--border);
            border-radius: 8px;
            padding: 20px;
            margin-bottom: 20px;
        }
        .card-title {
            font-weight: 700;
            font-size: 1.15rem;
            margin-bottom: 16px;
            color: #58a6ff;
            display: flex;
            align-items: center;
            justify-content: space-between;
            border-bottom: 1px solid rgba(255,255,255,0.05);
            padding-bottom: 10px;
        }
        .grid {
            display: grid;
            grid-template-columns: repeat(auto-fill, minmax(310px, 1fr));
            gap: 16px;
        }
        .field {
            display: flex;
            flex-direction: column;
            gap: 4px;
        }
        .field-label {
            font-size: 0.9rem;
            font-weight: 600;
            color: #e6edf3;
            font-family: monospace;
        }
        .field-desc {
            font-size: 0.75rem;
            color: var(--text-muted);
            line-height: 1.3;
            margin-bottom: 4px;
        }
        input[type="text"] {
            background: #0d1117;
            border: 1px solid var(--border);
            color: #fff;
            padding: 9px 12px;
            border-radius: 6px;
            font-size: 0.95rem;
            transition: border-color 0.2s;
        }
        input[type="text"]:focus {
            outline: none;
            border-color: var(--accent);
        }
        .btn-browse {
            background: var(--accent);
            color: #fff;
            border: none;
            padding: 9px 16px;
            border-radius: 6px;
            cursor: pointer;
            font-weight: 600;
            font-size: 0.88rem;
            white-space: nowrap;
            transition: background 0.2s;
        }
        .btn-browse:hover { background: var(--accent-hover); }
        .btn-clear {
            background: rgba(239, 68, 68, 0.15);
            color: #fca5a5;
            border: 1px solid rgba(239, 68, 68, 0.4);
            padding: 9px 14px;
            border-radius: 6px;
            cursor: pointer;
            font-weight: 600;
            font-size: 0.88rem;
            white-space: nowrap;
            transition: all 0.2s;
        }
        .btn-clear:hover { background: rgba(239, 68, 68, 0.35); }
        .pill-btn {
            background: rgba(255, 255, 255, 0.08);
            border: 1px solid var(--border);
            color: #c9d1d9;
            padding: 5px 12px;
            border-radius: 9999px;
            font-size: 0.8rem;
            cursor: pointer;
            font-family: monospace;
            transition: all 0.2s;
        }
        .pill-btn:hover {
            background: rgba(139, 92, 246, 0.25);
            border-color: var(--accent);
            color: #fff;
        }
        .footer-bar {
            position: sticky;
            bottom: 20px;
            background: rgba(22, 27, 34, 0.95);
            backdrop-filter: blur(10px);
            border: 1px solid var(--border);
            border-radius: 8px;
            padding: 16px 24px;
            display: flex;
            align-items: center;
            justify-content: space-between;
            box-shadow: 0 10px 25px rgba(0,0,0,0.6);
            margin-top: 30px;
        }
        .btn-submit {
            background: var(--success);
            color: #fff;
            border: none;
            padding: 12px 28px;
            border-radius: 6px;
            font-size: 1rem;
            font-weight: 700;
            cursor: pointer;
            transition: background 0.2s;
        }
        .btn-submit:hover { background: #2ea043; }
        .checkbox-label {
            display: flex;
            align-items: center;
            gap: 8px;
            font-size: 0.9rem;
            color: var(--text);
            cursor: pointer;
        }
    </style>
</head>
<body>
    <div class="container">
        <div class="header">
            <div>
                <h1>SunOne Aimbot 2 — Web Configurator</h1>
                <div style="font-size: 0.85rem; color: var(--text-muted); margin-top: 4px;">
                    Управление параметрами нод в файле <code>node_graphs.ini</code>
                </div>
            </div>
            <div style="display: flex; align-items: center; gap: 12px;">
                <span class="badge">DirectML Engine</span>
                <form method="POST" action="/shutdown" style="margin: 0;" onsubmit="return confirm('Вы уверены, что хотите остановить веб-сервер?');">
                    <button type="submit" class="btn" style="padding: 6px 12px; font-size: 0.8rem; background: #dc2626; border-color: #ef4444; border-radius: 6px; box-shadow: none;">🛑 Остановить сервер</button>
                </form>
            </div>
        </div>

        {% with messages = get_flashed_messages() %}
            {% if messages %}
                {% for message in messages %}
                    <div class="alert">
                        ✓ {{ message }}
                    </div>
                {% endfor %}
            {% endif %}
        {% endwith %}

        <!-- Управление профилями -->
        <div style="background: rgba(30, 41, 59, 0.7); border: 1px solid var(--border); border-radius: 8px; padding: 14px 20px; margin-bottom: 24px; display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 14px;">
            <div style="display: flex; align-items: center; gap: 10px; flex-wrap: wrap;">
                <span style="font-weight: 600; color: #a5b4fc; display: flex; align-items: center; gap: 6px;">🎮 Профиль игры:</span>
                <form method="POST" action="/profile/load" style="display: flex; gap: 8px; align-items: center; margin: 0;">
                    <select name="profile_name" style="padding: 7px 12px; border-radius: 6px; background: #0f172a; border: 1px solid var(--border); color: #fff; font-size: 0.9rem; min-width: 140px;">
                        {% for p in profiles %}
                            <option value="{{ p }}">{{ p }}</option>
                        {% endfor %}
                    </select>
                    <button type="submit" class="btn" style="padding: 7px 14px; background: #4f46e5; font-size: 0.85rem;">📂 Загрузить</button>
                </form>
            </div>
            <form method="POST" action="/profile/save_as" style="display: flex; gap: 8px; align-items: center; margin: 0; flex-wrap: wrap;">
                <input type="text" name="new_profile_name" placeholder="Имя нового профиля (например CS2)" style="padding: 7px 12px; border-radius: 6px; background: #0f172a; border: 1px solid var(--border); color: #fff; font-size: 0.85rem; width: 230px;" required>
                <button type="submit" class="btn" style="padding: 7px 14px; background: #059669; font-size: 0.85rem;">💾 Сохранить как...</button>
            </form>
        </div>

        <form method="POST" action="/save">
            <div class="tabs">
                {% for page_name in pages.keys() %}
                    <button type="button" class="tab-btn {% if loop.first %}active{% endif %}" onclick="openTab('{{ loop.index0 }}', this)">
                        {{ page_name }}
                    </button>
                {% endfor %}
            </div>

            {% for page_name, nodes in pages.items() %}
                <div id="tab-{{ loop.index0 }}" class="tab-content {% if loop.first %}active{% endif %}">
                    {% for node_info in nodes %}
                        <div class="card">
                            <div class="card-title">
                                <span>{{ node_info.title }}</span>
                                <span style="font-size: 0.75rem; color: var(--text-muted); font-weight: normal;">{{ node_info.raw_name }}</span>
                            </div>
                            <div class="grid">
                                {% for field in node_info.fields %}
                                    {% if field.key == "collect_output_dir" %}
                                        <div class="field" style="grid-column: 1 / -1; background: rgba(139, 92, 246, 0.08); padding: 18px; border-radius: 8px; border: 1px dashed rgba(139, 92, 246, 0.4); margin-bottom: 10px;">
                                            <div class="field-label" style="font-size: 1.05rem; color: #c4b5fd;">📁 Папка для сохранения датасета</div>
                                            <div class="field-desc" style="color: #cbd5e1; font-size: 0.85rem; margin-bottom: 10px;">
                                                {{ field.desc }}
                                            </div>
                                            <div style="display: flex; gap: 8px; align-items: center;">
                                                <input type="text" id="collect_dir_input" name="val_{{ field.line_idx }}" value="{{ field.val }}" placeholder="Папка не указана (запись выключена)" style="flex: 1;" oninput="updateDirStatus(this.value)">
                                                <button type="button" class="btn-browse" onclick="chooseFolder(this, 'collect_dir_input')">📂 Обзор...</button>
                                                <button type="button" class="btn-clear" onclick="clearFolder('collect_dir_input')">❌ Очистить</button>
                                            </div>
                                            <div style="display: flex; gap: 8px; align-items: center; margin-top: 10px; flex-wrap: wrap;">
                                                <span style="font-size: 0.8rem; color: var(--text-muted);">Быстрый выбор:</span>
                                                <button type="button" class="pill-btn" onclick="setPreset('collect_dir_input', 'C:\\\\gameDataset')">C:\\gameDataset</button>
                                                <button type="button" class="pill-btn" onclick="setPreset('collect_dir_input', 'datasets')">datasets (рядом с ai.exe)</button>
                                                <button type="button" class="pill-btn" onclick="setPreset('collect_dir_input', 'D:\\\\gameDataset')">D:\\gameDataset</button>
                                            </div>
                                            <div id="dir_status_badge" style="margin-top: 12px; font-size: 0.88rem; font-weight: 600;"></div>
                                        </div>
                                    {% else %}
                                        <div class="field">
                                            <div class="field-label">{{ field.key }}</div>
                                            {% if field.desc %}
                                                <div class="field-desc">{{ field.desc }}</div>
                                            {% endif %}
                                            <input type="text" name="val_{{ field.line_idx }}" value="{{ field.val }}">
                                        </div>
                                    {% endif %}
                                {% endfor %}
                            </div>
                        </div>
                    {% endfor %}
                </div>
            {% endfor %}

            <div class="footer-bar">
                <div style="display: flex; align-items: center; gap: 12px; color: #cbd5e1; font-size: 0.95rem;">
                    <span style="font-size: 1.4rem;">⚡</span>
                    <div>
                        <div><b>После сохранения нажмите <kbd style="background: #21262d; border: 1px solid #484f58; padding: 2px 8px; border-radius: 4px; font-family: monospace; color: #58a6ff; font-weight: bold;">F4</kbd></b> на клавиатуре</div>
                        <div style="font-size: 0.78rem; color: var(--text-muted); margin-top: 2px;">Клавиша F4 мгновенно применит новые параметры в игре без перезапуска</div>
                    </div>
                </div>
                <button type="submit" class="btn-submit">💾 Сохранить настройки</button>
            </div>
        </form>
    </div>

    <script>
        function openTab(tabId, btn) {
            document.querySelectorAll('.tab-content').forEach(el => el.classList.remove('active'));
            document.querySelectorAll('.tab-btn').forEach(el => el.classList.remove('active'));
            document.getElementById('tab-' + tabId).classList.add('active');
            btn.classList.add('active');
        }

        function updateDirStatus(val) {
            const badge = document.getElementById('dir_status_badge');
            if (!badge) return;
            val = (val || '').trim();
            if (val) {
                badge.innerHTML = `<span style="color: #7ee787;">🟢 Папка выбрана: <code>${val}</code>. Кадры и разметка будут сохраняться сюда.</span>`;
            } else {
                badge.innerHTML = `<span style="color: #f87171;">⚪ Папка не выбрана — запись датасета полностью отключена (файлы никуда не сохраняются).</span>`;
            }
        }

        async function chooseFolder(btn, inputId) {
            const originalText = btn.innerText;
            btn.innerText = "⏳ Выбор...";
            btn.disabled = true;
            try {
                const controller = new AbortController();
                const timeoutId = setTimeout(() => controller.abort(), 60000);
                const res = await fetch('/api/browse_folder', { 
                    method: 'POST',
                    signal: controller.signal
                });
                clearTimeout(timeoutId);
                const data = await res.json();
                if (data && data.folder) {
                    const el = document.getElementById(inputId);
                    el.value = data.folder;
                    updateDirStatus(data.folder);
                } else if (data && data.error) {
                    console.warn("Folder picker:", data.error);
                }
            } catch (e) {
                if (e.name === 'AbortError') {
                    alert("Время ожидания выбора папки истекло.");
                } else {
                    console.error("Folder picker error:", e);
                }
            } finally {
                btn.innerText = originalText;
                btn.disabled = false;
            }
        }

        function clearFolder(inputId) {
            const el = document.getElementById(inputId);
            el.value = '';
            updateDirStatus('');
        }

        function setPreset(inputId, path) {
            const el = document.getElementById(inputId);
            el.value = path;
            updateDirStatus(path);
        }

        document.addEventListener('DOMContentLoaded', () => {
            const el = document.getElementById('collect_dir_input');
            if (el) updateDirStatus(el.value);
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

    raw_pages = {}
    for e in entries:
        p = e["page"]
        n = e["node"]
        if p not in raw_pages:
            raw_pages[p] = {}
        if n not in raw_pages[p]:
            raw_pages[p][n] = []
        raw_pages[p][n].append(e)

    pages = {}
    for p, nodes in raw_pages.items():
        pages[p] = []
        for n, fields in nodes.items():
            identified_title = identify_node(fields)
            pages[p].append({
                "title": identified_title if identified_title else f"Параметры {n}",
                "raw_name": n,
                "fields": fields
            })

    profiles = get_profiles_list()
    return render_template_string(HTML_TEMPLATE, pages=pages, profiles=profiles)

@app.route("/profile/load", methods=["POST"])
def profile_load():
    name = request.form.get("profile_name", "").strip()
    if not name:
        return redirect("/")
    src = os.path.join(PROFILES_DIR, f"{name}.ini")
    if os.path.exists(src):
        try:
            shutil.copyfile(src, CONFIG_FILE)
            flash(f"Профиль «{name}» успешно активирован в node_graphs.ini! Нажмите F4 на клавиатуре.")
        except Exception as ex:
            flash(f"Ошибка загрузки профиля: {ex}")
    return redirect("/")

@app.route("/profile/save_as", methods=["POST"])
def profile_save_as():
    name = request.form.get("new_profile_name", "").strip()
    # Очищаем имя от недопустимых символов пути
    name = re.sub(r'[^\w\s\-\.]', '', name).strip()
    if not name:
        flash("Укажите корректное имя профиля!")
        return redirect("/")
    dest = os.path.join(PROFILES_DIR, f"{name}.ini")
    if os.path.exists(CONFIG_FILE):
        try:
            shutil.copyfile(CONFIG_FILE, dest)
            flash(f"Текущие настройки сохранены как профиль «{name}»!")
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
        <title>Сервер остановлен</title>
        <style>
            body { background: #0f172a; color: #f8fafc; font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; display: flex; align-items: center; justify-content: center; height: 100vh; margin: 0; text-align: center; }
            .card { background: #1e293b; padding: 36px 48px; border-radius: 12px; border: 1px solid #334155; box-shadow: 0 10px 25px -5px rgba(0, 0, 0, 0.5); }
            h2 { color: #f87171; margin-top: 0; }
            p { color: #94a3b8; font-size: 1.05rem; }
        </style>
    </head>
    <body>
        <div class="card">
            <h2>🛑 Веб-сервер выключен</h2>
            <p>Процесс сервера остановлен, память освобождена.</p>
            <p style="font-size: 0.9rem; color: #64748b;">Эту вкладку можно закрыть.</p>
        </div>
    </body>
    </html>
    """

@app.route("/api/browse_folder", methods=["POST"])
def browse_folder():
    """Запускает choose_folder.py в отдельном процессе, чтобы Tkinter работал в основном потоке"""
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
            err = res.stderr.strip()
            return jsonify({"folder": "", "error": err}), 500
    except subprocess.TimeoutExpired:
        return jsonify({"folder": "", "error": "Таймаут ожидания выбора папки"}), 408
    except Exception as e:
        return jsonify({"folder": "", "error": str(e)}), 500

@app.route("/save", methods=["POST"])
def save():
    lines, entries = parse_node_graphs()
    if lines is None:
        return redirect("/")

    entry_map = {e["line_idx"]: e for e in entries}
    saved_collect_dir = None

    for form_key, form_val in request.form.items():
        if form_key.startswith("val_"):
            line_idx = int(form_key[4:])
            if line_idx in entry_map:
                e = entry_map[line_idx]
                val = form_val.strip()
                if e["type"] == "PARAM":
                    # Защита от недопустимых значений в C++ валидаторе нод (min_speed должен быть >= 0.01)
                    if e["key"] in ("min_speed", "max_speed"):
                        try:
                            fval = float(val)
                            if fval < 0.01:
                                fval = 0.01
                            val = f"{fval:g}"
                        except ValueError:
                            pass
                    lines[line_idx] = f'PARAM "{e["key"]}" {val}\n'
                elif e["type"] == "TEXT":
                    # В node_graphs.ini парсер std::quoted использует '\' как escape-символ.
                    # Пути Windows должны быть с прямыми слэшами '/', иначе парсер ломается.
                    if "\\" in val:
                        val = val.replace("\\", "/")
                    lines[line_idx] = f'TEXT "{e["key"]}" "{val}"\n'
                    if e["key"] == "collect_output_dir":
                        saved_collect_dir = val

    with open(CONFIG_FILE, "w", encoding="utf-8") as f:
        f.writelines(lines)

    # Синхронизируем collect_output_dir в config.ini для консистентности
    if saved_collect_dir is not None and os.path.exists(CONFIG_INI_FILE):
        try:
            with open(CONFIG_INI_FILE, "r", encoding="utf-8") as f:
                ini_content = f.read()
            ini_content = re.sub(
                r'collect_output_dir\s*=.*',
                f'collect_output_dir = {saved_collect_dir}',
                ini_content
            )
            with open(CONFIG_INI_FILE, "w", encoding="utf-8") as f:
                f.write(ini_content)
        except Exception as ex:
            print(f"Не удалось обновить config.ini: {ex}")

    flash("Настройки сохранены в node_graphs.ini! Нажмите клавишу F4 на клавиатуре для применения в игре.")
    return redirect("/")

if __name__ == "__main__":
    print(f"==================================================")
    print(f" Веб-конфигуратор SunOne Aimbot 2 запущен!")
    print(f" Откройте в браузере: http://127.0.0.1:5000")
    print(f"==================================================")
    app.run(host="0.0.0.0", port=5000)
