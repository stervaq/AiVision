import sys
import os

def main():
    try:
        import tkinter as tk
        from tkinter import filedialog
        root = tk.Tk()
        root.withdraw()
        # Принудительно выводим окно на передний план поверх браузера
        root.attributes("-topmost", True)
        root.focus_force()
        folder = filedialog.askdirectory(
            title="Выберите папку для сохранения датасета",
            parent=root
        )
        root.destroy()
        if folder:
            sys.stdout.write(folder.replace("\\", "/"))
            sys.stdout.flush()
    except Exception as e:
        sys.stderr.write(str(e))
        sys.exit(1)

if __name__ == "__main__":
    main()
