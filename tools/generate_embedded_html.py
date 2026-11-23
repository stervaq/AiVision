import os

script_dir = os.path.dirname(os.path.abspath(__file__))
root_dir = os.path.dirname(script_dir)

html_path = os.path.join(root_dir, "sunone_aimbot_2", "web_server", "web_ui.html")
header_path = os.path.join(root_dir, "sunone_aimbot_2", "web_server", "embedded_html.h")

with open(html_path, "r", encoding="utf-8") as f:
    html = f.read()

content = (
    "#pragma once\n"
    "#include <string>\n\n"
    "namespace WebUI {\n"
    "inline const std::string& GetEmbeddedHtml() {\n"
    '    static const std::string s_html = R"rawhtml(\n'
    + html +
    '\n)rawhtml";\n'
    "    return s_html;\n"
    "}\n"
    "}\n"
)

with open(header_path, "w", encoding="utf-8") as f:
    f.write(content)

print("embedded_html.h generated successfully!")
