# APK-обёртка для «Золотой погони»

Это минимальный Android-проект: полноэкранный `WebView`, который открывает веб-версию игры
(https://lorgrzxc.github.io/golden-chase/) и работает как обычное приложение.

Собрать готовый APK в этой среде нельзя (нет Java/Android SDK), но проект открывается в
Android Studio и собирается там без кода:

1. Установи Android Studio (JDK и SDK идут в комплекте).
2. Открой папку `android/` как проект.
3. Дождись синхронизации Gradle.
4. Собери: `Build → Build Bundle(s) / APK(s) → Build APK(s)`.

Готовый файл появится в `android/app/build/outputs/apk/debug/app-debug.apk`.

Для телефона проще всего уже сейчас поставить веб-версию как PWA: открыть
https://lorgrzxc.github.io/golden-chase/ в браузере телефона и выбрать
«Добавить на главный экран» — получится полноэкранный запуск без APK.
