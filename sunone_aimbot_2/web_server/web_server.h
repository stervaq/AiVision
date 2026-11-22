#pragma once

namespace WebUI {
    // Запуск встроенного веб-сервера AiVision в фоновом потоке
    void StartWebServer(int port = 5000);

    // Остановка сервера
    void StopWebServer();

    // Проверка, работает ли сервер
    bool IsWebServerRunning();
}
