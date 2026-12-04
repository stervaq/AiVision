#pragma once
#include <string>

namespace WebUI {
inline const std::string& GetEmbeddedHtml() {
    static const std::string s_html = R"rawhtml(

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
    
        .toast {
            position: fixed;
            top: 24px;
            right: 24px;
            background: #18181b;
            border: 1px solid #3f3f46;
            color: #ffffff;
            padding: 14px 22px;
            border-radius: 8px;
            font-size: 0.9rem;
            font-weight: 500;
            box-shadow: 0 10px 30px rgba(0, 0, 0, 0.8);
            display: none;
            z-index: 1000;
            transition: opacity 0.2s ease;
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
                <form onsubmit="event.preventDefault(); shutdownApp();" style="margin: 0;">
                    <button type="submit" class="btn-shutdown" data-i18n="btn_shutdown">Выключить сервер</button>
                </form>
            </div>
        </div>

        <div id="toast" class="toast"></div>

        <!-- PROFILE TOOLBAR -->
        <div class="profile-bar">
            <div class="profile-section">
                <label data-i18n="profile_label">Профиль:</label>
                <form onsubmit="event.preventDefault(); loadProfile();" style="display: flex; gap: 8px; margin: 0;">
                    <select id="profile_select" class="profile-select">
                        
                    </select>
                    <button type="submit" class="btn btn-secondary" data-i18n="btn_load">Загрузить</button>
                </form>
            </div>
            <div class="profile-section">
                <form onsubmit="event.preventDefault(); savePreset();" style="display: flex; gap: 8px; margin: 0;">
                    <input type="text" id="preset_input" name="new_profile_name" placeholder="Имя пресета" style="padding: 7px 12px; border-radius: 6px; background: var(--bg-inset); border: 1px solid var(--border); color: #fff; font-size: 0.88rem; width: 170px;">
                    <button type="submit" class="btn btn-secondary" data-i18n="btn_save_preset">Сохранить</button>
                </form>
            </div>
        </div>

        <!-- MAIN FORM -->
        <form id="mainForm" novalidate onsubmit="event.preventDefault(); saveConfig();">
            
            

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

                        
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_sens">Чувствительность</label>
                            <div class="slider-row">
                                <input type="range" id="range_aim_sens" min="0.01" max="20.0" step="0.01" oninput="syncDual('aim_sens', this.value)">
                                <input type="number" id="input_aim_sens" data-cfg="aim_sens" min="0.01" step="any" oninput="syncDual('aim_sens', this.value)">
                            </div>
                        </div>

                        <div style="display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-top: 18px;">
                            <div class="field-group" style="margin-bottom: 0;">
                                <label class="field-label" data-i18n="field_fov_x">Зона FOV X</label>
                                <input type="number" id="input_aim_fov_x" data-cfg="aim_fov_x" step="any" style="width: 100%; padding: 7px 10px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                            </div>
                            <div class="field-group" style="margin-bottom: 0;">
                                <label class="field-label" data-i18n="field_fov_y">Зона FOV Y</label>
                                <input type="number" id="input_aim_fov_y" data-cfg="aim_fov_y" step="any" style="width: 100%; padding: 7px 10px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                            </div>
                        </div>

                        <div style="display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-top: 14px;">
                            <div class="field-group" style="margin-bottom: 0;">
                                <label class="field-label" data-i18n="field_yaw">Множитель Yaw (X)</label>
                                <input type="number" id="input_aim_yaw" data-cfg="aim_yaw" min="0.00001" step="any" style="width: 100%; padding: 7px 10px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                            </div>
                            <div class="field-group" style="margin-bottom: 0;">
                                <label class="field-label" data-i18n="field_pitch">Множитель Pitch (Y)</label>
                                <input type="number" id="input_aim_pitch" data-cfg="aim_pitch" min="0.00001" step="any" style="width: 100%; padding: 7px 10px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                            </div>
                        </div>
                        <div style="font-size: 0.71rem; color: #a1a1aa; margin-top: 6px;" data-i18n="hint_yaw_pitch">
                            Калибровка угла поворота под игру (например, 0.044 для Deadlock/Source или своё значение под другую игру).
                        </div>

                        <div class="field-group" style="margin-top: 18px; margin-bottom: 0;">
                            <label class="field-label" data-i18n="field_input_method">Метод эмуляции мыши</label>
                            <select id="select_app_input_method" data-cfg="app_input_method" onchange="toggleMakcuPanel()" style="width: 100%; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff; font-size: 0.85rem; font-family: inherit; cursor: pointer; outline: none;">
                                <option value="WIN32">Win32 (Standard / Universal)</option>
                                <option value="GHUB">Logitech G HUB (Hardware Driver)</option>
                                <option value="RAZER">Razer Synapse (rzctl Driver)</option>
                                <option value="ARDUINO">Arduino (USB Serial COM)</option>
                                <option value="RP2350">RP2350 (USB Serial COM)</option>
                                <option value="KMBOX_NET">Kmbox Net (Network / Ethernet)</option>
                                <option value="KMBOX_A">Kmbox B+ / Pro</option>
                                <option value="MAKCU">Makcu Controller</option>
                            </select>
                            <div style="font-size: 0.72rem; color: #a1a1aa; margin-top: 6px;" data-i18n="hint_input_method">
                                Win32 работает везде. G HUB и Razer активируют эмуляцию через драйверы мыши.
                            </div>

                            <div id="makcu_settings_panel" style="display: none; margin-top: 14px; padding: 14px; background: var(--bg-card-subtle); border: 1px solid var(--border); border-radius: 8px;">
                                <div style="display: flex; align-items: center; justify-content: space-between; margin-bottom: 12px;">
                                    <span style="font-size: 0.82rem; font-weight: 600; color: #e4e4e7;" data-i18n="makcu_panel_title">Настройки Makcu</span>
                                    <span id="makcu_status_badge" style="font-size: 0.72rem; font-weight: 600; padding: 3px 8px; border-radius: 999px; background: rgba(244, 63, 94, 0.14); color: #f43f5e;">○ Отключено</span>
                                </div>

                                <div class="field-group" style="margin-bottom: 12px;">
                                    <label class="field-label" data-i18n="field_makcu_port">COM-порт Makcu</label>
                                    <select id="select_app_makcu_port" data-cfg="app_makcu_port" style="width: 100%; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff; font-size: 0.85rem; font-family: inherit; cursor: pointer; outline: none;">
                                        <option value="COM0">COM0</option>
                                    </select>
                                </div>

                                <div class="toggle-row" style="padding: 8px 0 0 0; border-top: 1px solid var(--border);">
                                    <span class="toggle-title" style="font-size: 0.82rem;" data-i18n="opt_makcu_enable_keys">Читать кнопки мыши с платы Makcu</span>
                                    <label class="switch">
                                        <input type="checkbox" id="check_app_makcu_enable_keys" data-cfg="app_makcu_enable_keys">
                                        <span class="slider-switch"></span>
                                    </label>
                                </div>
                                <div style="font-size: 0.71rem; color: #a1a1aa; margin-top: 6px;" data-i18n="hint_makcu_enable_keys">
                                    Включайте, если физическая мышь подключена напрямую в Makcu. Если мышь в ПК — оставьте выкл.
                                </div>
                            </div>
                        </div>
                    </div>

                    <div class="card">
                        <div class="card-title" data-i18n="card_offset">Точка прицеливания</div>

                        <div class="field-group" style="margin-bottom: 16px;">
                            <label class="field-label" data-i18n="field_target_team">Команда врагов (Цель)</label>
                            <select id="select_aim_target_team" data-cfg="aim_target_team" style="width: 100%; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff; font-size: 0.85rem; font-family: inherit; cursor: pointer; outline: none;">
                                <option value="all" data-i18n="team_all">Все (DM / FFA — и CT, и T)</option>
                                <option value="ct" data-i18n="team_ct">Только CT (вы играете за T)</option>
                                <option value="t" data-i18n="team_t">Только T (вы играете за CT)</option>
                            </select>
                            <div style="font-size: 0.72rem; color: #a1a1aa; margin-top: 6px;" data-i18n="hint_target_team">
                                Чтобы не наводиться на союзников, выберите команду соперника (для модели cs_v5_teams_s).
                            </div>
                        </div>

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

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_head_offset">Смещение головы (Head Y)</label>
                            <div class="slider-row">
                                <input type="range" id="range_aim_head_y_offset" min="0.0" max="0.80" step="0.01" oninput="updateHeadOffset(this.value)">
                                <input type="number" id="input_aim_head_y_offset" data-cfg="aim_head_y_offset" step="any" oninput="updateHeadOffset(this.value)">
                            </div>
                        </div>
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
                        <div class="field-group">
                            <label class="field-label" data-i18n="field_min_speed">Мин. скорость (доводка)</label>
                            <div class="slider-row">
                                <input type="range" id="range_speed_min_speed" min="0.01" max="0.5" step="0.01" oninput="updateSpeedParam('speed_min_speed', this.value)">
                                <input type="number" id="input_speed_min_speed" data-cfg="speed_min_speed" step="any" oninput="updateSpeedParam('speed_min_speed', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_max_speed">Макс. скорость (рывок)</label>
                            <div class="slider-row">
                                <input type="range" id="range_speed_max_speed" min="0.05" max="1.5" step="0.01" oninput="updateSpeedParam('speed_max_speed', this.value)">
                                <input type="number" id="input_speed_max_speed" data-cfg="speed_max_speed" step="any" oninput="updateSpeedParam('speed_max_speed', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_near_radius">Радиус торможения (Near)</label>
                            <div class="slider-row">
                                <input type="range" id="range_speed_near_radius" min="0" max="120" step="1" oninput="updateSpeedParam('speed_near_radius', this.value)">
                                <input type="number" id="input_speed_near_radius" data-cfg="speed_near_radius" step="any" oninput="updateSpeedParam('speed_near_radius', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_snap_radius">Радиус захвата (Snap)</label>
                            <div class="slider-row">
                                <input type="range" id="range_speed_snap_radius" min="0" max="15" step="0.05" oninput="updateSpeedParam('speed_snap_radius', this.value)">
                                <input type="number" id="input_speed_snap_radius" data-cfg="speed_snap_radius" step="any" oninput="updateSpeedParam('speed_snap_radius', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_snap_boost">Множитель захвата (Boost)</label>
                            <div class="slider-row">
                                <input type="range" id="range_speed_snap_boost" min="0" max="3.0" step="0.05" oninput="updateSpeedParam('speed_snap_boost', this.value)">
                                <input type="number" id="input_speed_snap_boost" data-cfg="speed_snap_boost" step="any" oninput="updateSpeedParam('speed_snap_boost', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_exponent">Плавность кривой (Exponent)</label>
                            <div class="slider-row">
                                <input type="range" id="range_speed_exponent" min="0.2" max="4.0" step="0.05" oninput="updateSpeedParam('speed_exponent', this.value)">
                                <input type="number" id="input_speed_exponent" data-cfg="speed_exponent" step="any" oninput="updateSpeedParam('speed_exponent', this.value)">
                            </div>
                        </div>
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
                        <div class="toggle-row" style="grid-column: 1 / -1; background: var(--bg-card-subtle); padding: 12px 18px; border-radius: 8px;">
                            <span class="toggle-title" data-i18n="opt_enable_wind">Включить физику Windmouse</span>
                            <label class="switch">
                                <input type="checkbox" id="check_wind_enabled" data-cfg="wind_enabled">
                                <span class="slider-switch"></span>
                            </label>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_wind_g">Тяга к цели (Gravity, G)</label>
                            <div class="slider-row">
                                <input type="range" id="range_wind_wind_G" min="2" max="25" step="0.5" oninput="updateWindParam('wind_wind_G', this.value)">
                                <input type="number" id="input_wind_wind_G" data-cfg="wind_wind_G" step="0.5" oninput="updateWindParam('wind_wind_G', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_wind_w">Дрожание руки (Wind, W)</label>
                            <div class="slider-row">
                                <input type="range" id="range_wind_wind_W" min="1" max="20" step="0.5" oninput="updateWindParam('wind_wind_W', this.value)">
                                <input type="number" id="input_wind_wind_W" data-cfg="wind_wind_W" step="0.5" oninput="updateWindParam('wind_wind_W', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_wind_d">Трение / Тормоз (Damping, D)</label>
                            <div class="slider-row">
                                <input type="range" id="range_wind_wind_D" min="2" max="25" step="0.5" oninput="updateWindParam('wind_wind_D', this.value)">
                                <input type="number" id="input_wind_wind_D" data-cfg="wind_wind_D" step="0.5" oninput="updateWindParam('wind_wind_D', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_wind_m">Макс. шаг (Max Step, M)</label>
                            <div class="slider-row">
                                <input type="range" id="range_wind_wind_M" min="2" max="25" step="0.5" oninput="updateWindParam('wind_wind_M', this.value)">
                                <input type="number" id="input_wind_wind_M" data-cfg="wind_wind_M" step="0.5" oninput="updateWindParam('wind_wind_M', this.value)">
                            </div>
                        </div>
                    </div>
                </div>
            </div>

            <!-- TAB 4: VISUALS -->
            <div id="tab-visuals" class="tab-pane">
                <div class="card-grid">
                    <div class="card">
                        <div class="card-title" data-i18n="card_overlay">Оверлей экрана</div>

                        <div class="toggle-row">
                            <span class="toggle-title" data-i18n="opt_boxes">Рамки вокруг целей (Boxes)</span>
                            <label class="switch">
                                <input type="checkbox" id="check_vis_draw_boxes" data-cfg="vis_draw_boxes">
                                <span class="slider-switch"></span>
                            </label>
                        </div>

                        <div class="toggle-row">
                            <span class="toggle-title" data-i18n="opt_fov">Круг зоны захвата (FOV Circle)</span>
                            <label class="switch">
                                <input type="checkbox" id="check_vis_draw_circle" data-cfg="vis_draw_circle">
                                <span class="slider-switch"></span>
                            </label>
                        </div>

                        <div class="toggle-row">
                            <span class="toggle-title" data-i18n="opt_correction">Демонстрация коррекции (Ball)</span>
                            <label class="switch">
                                <input type="checkbox" id="check_vis_show_correction" data-cfg="vis_show_correction">
                                <span class="slider-switch"></span>
                            </label>
                        </div>

                        <div class="toggle-row">
                            <span class="toggle-title" data-i18n="opt_future">Траектория упреждения (Trail)</span>
                            <label class="switch">
                                <input type="checkbox" id="check_vis_draw_future" data-cfg="vis_draw_future">
                                <span class="slider-switch"></span>
                            </label>
                        </div>
                    </div>

                    <div class="card">
                        <div class="card-title" data-i18n="card_vision">Детектор компьютерного зрения</div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_conf">Порог уверенности ИИ</label>
                            <div class="slider-row">
                                <input type="range" id="range_vision_confidence_threshold" min="0.01" max="0.8" step="0.01" oninput="syncDual('vision_confidence_threshold', this.value)">
                                <input type="number" id="input_vision_confidence_threshold" data-cfg="vision_confidence_threshold" step="any" min="0.01" max="0.95" oninput="syncDual('vision_confidence_threshold', this.value)">
                            </div>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_res">Разрешение захвата</label>
                            <select id="select_vision_detection_resolution" data-cfg="vision_detection_resolution" style="width: 100%; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                                <option value="160">160 px (Fast)</option>
                                <option value="320">320 px (Balanced)</option>
                                <option value="640">640 px (Long Range)</option>
                            </select>
                        </div>

                        <div class="field-group">
                            <label class="field-label" data-i18n="field_fps">Ограничение FPS оверлея</label>
                            <input type="number" id="input_vis_overlay_fps" data-cfg="vis_overlay_fps" style="width: 100%; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                        </div>
                    </div>
                </div>
            </div>

            <!-- TAB 5: DATASET -->
            <div id="tab-dataset" class="tab-pane">
                <div class="card">
                    <div class="card-title" data-i18n="card_dataset">Сбор датасета и авторазметка</div>

                    <div class="toggle-row" style="background: var(--bg-card-subtle); padding: 14px 18px; border-radius: 8px; margin-bottom: 18px; border: 1px solid var(--border);">
                        <span class="toggle-title" style="font-weight: 600; font-size: 0.95rem;" data-i18n="opt_enable_recording">Включить запись снимков экрана</span>
                        <label class="switch">
                            <input type="checkbox" id="check_data_enabled" data-cfg="data_enabled">
                            <span class="slider-switch"></span>
                        </label>
                    </div>

                    <div class="field-group">
                        <label class="field-label" data-i18n="field_out_dir">Папка сохранения</label>
                        <div style="display: flex; gap: 8px;">
                            <input type="text" id="input_data_collect_output_dir" data-cfg="data_collect_output_dir" placeholder="Не выбрана (нажмите Обзор...)" style="flex: 1; padding: 8px 12px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff; font-size: 0.9rem;">
                            <button type="button" class="btn btn-primary" onclick="browseFolder('input_data_collect_output_dir')" data-i18n="btn_browse">Обзор...</button>
                            <button type="button" class="btn btn-secondary" onclick="document.getElementById('input_data_collect_output_dir').value=''" data-i18n="btn_clear">Очистить</button>
                        </div>
                    </div>

                    <div style="display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 16px; margin-top: 16px;">
                        <div class="toggle-row" style="background: var(--bg-card-subtle); padding: 12px 16px; border-radius: 8px;">
                            <span class="toggle-title" data-i18n="opt_autolabel">Авторазметка YOLO (.txt)</span>
                            <label class="switch">
                                <input type="checkbox" id="check_data_auto_label_data" data-cfg="data_auto_label_data">
                                <span class="slider-switch"></span>
                            </label>
                        </div>

                        <div class="toggle-row" style="background: var(--bg-card-subtle); padding: 12px 16px; border-radius: 8px;">
                            <span class="toggle-title" data-i18n="opt_record_fire">Запись только при стрельбе</span>
                            <label class="switch">
                                <input type="checkbox" id="check_data_collect_only_when_aimbot_running" data-cfg="data_collect_only_when_aimbot_running">
                                <span class="slider-switch"></span>
                            </label>
                        </div>

                        <div class="field-group" style="background: var(--bg-card-subtle); padding: 12px 16px; border-radius: 8px; margin-bottom: 0;">
                            <label class="field-label" data-i18n="field_interval">Интервал записи (каждый N-й кадр)</label>
                            <input type="number" id="input_data_collect_save_every_n_frames" data-cfg="data_collect_save_every_n_frames" style="width: 100%; padding: 6px 10px; background: var(--bg-inset); border: 1px solid var(--border); border-radius: 6px; color: #fff;">
                        </div>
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
                field_yaw: "Множитель Yaw (X)",
                field_pitch: "Множитель Pitch (Y)",
                hint_yaw_pitch: "Калибровка угла поворота под игру (например, 0.044 для Deadlock/Source или своё значение под другую игру).",
                field_input_method: "Метод эмуляции мыши",
                hint_input_method: "Win32 работает везде. G HUB и Razer активируют эмуляцию через драйверы мыши.",
                makcu_panel_title: "Настройки Makcu",
                field_makcu_port: "COM-порт Makcu",
                opt_makcu_enable_keys: "Читать кнопки мыши с платы Makcu",
                hint_makcu_enable_keys: "Включайте, если физическая мышь подключена напрямую в Makcu. Если мышь в ПК — оставьте выкл.",
                makcu_connected: "● Подключено",
                makcu_disconnected: "○ Отключено",
                card_offset: "Точка прицеливания",
                field_target_team: "Команда врагов (Цель)",
                team_all: "Все (DM / FFA — и CT, и T)",
                team_ct: "Только CT (вы играете за T)",
                team_t: "Только T (вы играете за CT)",
                hint_target_team: "Чтобы не наводиться на союзников, выберите команду соперника (для модели cs_v5_teams_s).",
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
                ph_out_dir: "Не выбрана (нажмите Обзор...)",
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
                field_yaw: "Game Yaw (X)",
                field_pitch: "Game Pitch (Y)",
                hint_yaw_pitch: "Game-specific turn calibration (e.g., 0.044 for Deadlock/Source or custom value for another game).",
                field_input_method: "Mouse Input Method",
                hint_input_method: "Win32 works universally. G HUB and Razer route movement through mouse drivers.",
                makcu_panel_title: "Makcu Settings",
                field_makcu_port: "Makcu COM Port",
                opt_makcu_enable_keys: "Read Mouse Buttons from Makcu",
                hint_makcu_enable_keys: "Enable when physical mouse is plugged into Makcu directly. Keep off if plugged into PC.",
                makcu_connected: "● Connected",
                makcu_disconnected: "○ Disconnected",
                card_offset: "Target Offset",
                field_target_team: "Enemy Team (Target)",
                team_all: "All (DM / FFA — both CT & T)",
                team_ct: "CT Only (you are T)",
                team_t: "T Only (you are CT)",
                hint_target_team: "Select enemy team so teammates are ignored (with cs_v5_teams_s model).",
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
                ph_out_dir: "Not selected (click Browse...)",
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
        let lastMakcuConnected = false;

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

            const headOffsetEl = document.getElementById('input_aim_head_y_offset');
            if (headOffsetEl) updateHeadOffset(headOffsetEl.value);

            updateMakcuStatusBadge(lastMakcuConnected);

            const outDirInput = document.getElementById('input_data_collect_output_dir');
            if (outDirInput) outDirInput.placeholder = t.ph_out_dir;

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
            syncDual('aim_head_y_offset', val);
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

            const minSpeed = parseFloat(document.getElementById('input_speed_min_speed')?.value) || 0.08;
            const maxSpeed = parseFloat(document.getElementById('input_speed_max_speed')?.value) || 0.3;
            const nearRadius = parseFloat(document.getElementById('input_speed_near_radius')?.value) || 25;
            const snapRadius = parseFloat(document.getElementById('input_speed_snap_radius')?.value) || 4;
            const snapBoost = parseFloat(document.getElementById('input_speed_snap_boost')?.value) || 1.0;
            const exponent = parseFloat(document.getElementById('input_speed_exponent')?.value) || 2.0;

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
            const G = parseFloat(document.getElementById('input_wind_wind_G')?.value) || 14;
            const W = parseFloat(document.getElementById('input_wind_wind_W')?.value) || 8;
            const D = parseFloat(document.getElementById('input_wind_wind_D')?.value) || 11;
            const M = parseFloat(document.getElementById('input_wind_wind_M')?.value) || 10;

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

        function showToast(msg, isError = false) {
            const toast = document.getElementById('toast');
            if (!toast) return;
            toast.textContent = msg;
            toast.style.borderColor = isError ? '#f43f5e' : '#3f3f46';
            toast.style.display = 'block';
            toast.style.opacity = '1';
            setTimeout(() => {
                toast.style.opacity = '0';
                setTimeout(() => { toast.style.display = 'none'; }, 200);
            }, 3000);
        }

        function toggleMakcuPanel() {
            const sel = document.getElementById('select_app_input_method');
            const panel = document.getElementById('makcu_settings_panel');
            if (sel && panel) {
                panel.style.display = (sel.value === 'MAKCU') ? 'block' : 'none';
            }
        }

        function updateMakcuStatusBadge(isConnected) {
            lastMakcuConnected = isConnected;
            const badge = document.getElementById('makcu_status_badge');
            if (!badge) return;
            const t = TRANSLATIONS[currentLang] || TRANSLATIONS.ru;
            if (isConnected) {
                badge.textContent = t.makcu_connected || '● Подключено';
                badge.style.background = 'rgba(34, 197, 94, 0.16)';
                badge.style.color = '#4ade80';
            } else {
                badge.textContent = t.makcu_disconnected || '○ Отключено';
                badge.style.background = 'rgba(244, 63, 94, 0.14)';
                badge.style.color = '#f43f5e';
            }
        }

        function populateMakcuPorts(comPorts, makcuPorts, configuredPort) {
            const sel = document.getElementById('select_app_makcu_port');
            if (!sel) return;
            const makcuSet = new Set(makcuPorts || []);
            const seen = new Set();
            const options = [];

            (comPorts || []).forEach(p => {
                if (!seen.has(p)) {
                    seen.add(p);
                    options.push({ val: p, label: makcuSet.has(p) ? `${p} (Makcu / CH343)` : p });
                }
            });

            if (configuredPort && !seen.has(configuredPort)) {
                seen.add(configuredPort);
                options.push({ val: configuredPort, label: configuredPort });
            }

            for (let i = 1; i <= 20; i++) {
                const p = 'COM' + i;
                if (!seen.has(p)) {
                    seen.add(p);
                    options.push({ val: p, label: p });
                }
            }

            sel.innerHTML = '';
            options.forEach(item => {
                const opt = document.createElement('option');
                opt.value = item.val;
                opt.textContent = item.label;
                sel.appendChild(opt);
            });
        }

        async function loadConfig() {
            try {
                const res = await fetch('/api/config');
                const data = await res.json();
                const p = data.params || {};

                populateMakcuPorts(data.com_ports || [], data.makcu_ports || [], p.app_makcu_port || '');
                updateMakcuStatusBadge(Boolean(data.makcu_connected));

                document.querySelectorAll('[data-cfg]').forEach(el => {
                    const cfgKey = el.getAttribute('data-cfg');
                    if (p[cfgKey] !== undefined) {
                        const val = p[cfgKey];
                        if (el.type === 'checkbox') {
                            el.checked = (val === '1' || val === 1 || val === true);
                        } else {
                            el.value = val;
                        }
                    }
                });

                toggleMakcuPanel();

                // Dual slider syncs
                for (const [key, val] of Object.entries(p)) {
                    const range = document.getElementById('range_' + key);
                    if (range) range.value = val;
                }

                if (p.aim_head_y_offset) {
                    updateHeadOffset(p.aim_head_y_offset);
                }

                drawSpeedCurve();
                drawWindMouse();

                // Profiles
                const sel = document.getElementById('profile_select');
                if (sel && data.profiles) {
                    sel.innerHTML = '';
                    data.profiles.forEach(name => {
                        const opt = document.createElement('option');
                        opt.value = name; opt.textContent = name;
                        sel.appendChild(opt);
                    });
                }
            } catch(e) {
                console.error("Failed to load config:", e);
                showToast(currentLang === 'ru' ? 'Ошибка загрузки конфига' : 'Config load error', true);
            }
        }

        async function saveConfig() {
            const payload = {};
            document.querySelectorAll('[data-cfg]').forEach(el => {
                const key = el.getAttribute('data-cfg');
                if (el.type === 'checkbox') {
                    payload[key] = el.checked ? '1' : '0';
                } else {
                    payload[key] = el.value;
                }
            });
            if (!payload['aim_yaw'] || parseFloat(payload['aim_yaw']) <= 0) payload['aim_yaw'] = '0.044';
            if (!payload['aim_pitch'] || parseFloat(payload['aim_pitch']) <= 0) payload['aim_pitch'] = '0.044';

            try {
                const res = await fetch('/api/save', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify(payload)
                });
                const data = await res.json();
                showToast(currentLang === 'ru' ? 'Настройки сохранены и применены в игре!' : 'Settings saved and applied in game!');
                setTimeout(loadConfig, 450);
            } catch(e) {
                showToast(currentLang === 'ru' ? 'Ошибка сохранения!' : 'Save error!', true);
            }
        }

        async function loadProfile() {
            const sel = document.getElementById('profile_select');
            if (!sel || !sel.value) return;
            try {
                const res = await fetch('/api/profile/load', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify({ name: sel.value })
                });
                await loadConfig();
                showToast(currentLang === 'ru' ? `Профиль «${sel.value}» загружен!` : `Profile «${sel.value}» loaded!`);
            } catch(e) {
                showToast(currentLang === 'ru' ? 'Ошибка загрузки профиля!' : 'Profile load error!', true);
            }
        }

        async function savePreset() {
            const input = document.getElementById('preset_input');
            if (!input || !input.value.trim()) return;
            const name = input.value.trim();
            try {
                const res = await fetch('/api/profile/save_as', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify({ name: name })
                });
                input.value = '';
                await loadConfig();
                showToast(currentLang === 'ru' ? `Профиль «${name}» сохранен!` : `Profile «${name}» saved!`);
            } catch(e) {
                showToast(currentLang === 'ru' ? 'Ошибка сохранения профиля!' : 'Profile save error!', true);
            }
        }

        async function shutdownApp() {
            if (!confirm(currentLang === 'ru' ? 'Выключить AiVision?' : 'Shutdown AiVision?')) return;
            document.body.innerHTML = `
                <div style="background: #09090b; color: #ffffff; font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; display: flex; align-items: center; justify-content: center; height: 100vh; margin: 0; text-align: center;">
                    <div style="background: #121215; padding: 36px 48px; border-radius: 12px; border: 1px solid #222226; box-shadow: 0 10px 30px rgba(0, 0, 0, 0.8);">
                        <h2 style="color: #f43f5e; margin-top: 0; font-size: 1.3rem;">AiVision выключен / App Stopped</h2>
                        <p style="color: #a1a1aa; font-size: 0.95rem;">Приложение завершило работу, все ресурсы освобождены.</p>
                        <p style="font-size: 0.85rem; color: #71717a;">Эту вкладку можно закрыть / You can close this tab.</p>
                    </div>
                </div>
            `;
            try {
                await fetch('/api/shutdown', { method: 'POST' });
            } catch(e) {}
        }

        async function browseFolder(inputId) {
            try {
                const res = await fetch('/api/browse_folder', { method: 'POST' });
                const data = await res.json();
                if (data.folder) {
                    const el = document.getElementById(inputId);
                    if (el) el.value = data.folder;
                }
            } catch(e) {
                console.error(e);
            }
        }

        document.addEventListener('DOMContentLoaded', () => {
            loadConfig();
            const savedLang = localStorage.getItem('aivision_lang') || 'ru';
            setLanguage(savedLang);
        });
    </script>
</body>
</html>

)rawhtml";
    return s_html;
}
}
