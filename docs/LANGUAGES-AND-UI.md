# Языки и UI Layout

В окне создания проекта выберите язык. Новые шаблоны создаются с HTML5 и собственным способом сборки. В папке проекта находятся исходники, package.json и инструкции README-LANGUAGE.md.

| Язык | Как запускается |
| --- | --- |
| Rust | Cargo собирает модуль wasm32-unknown-unknown. После установки целевой платформы выполните npm run build и npm run dev. |
| C++ | Emscripten создаёт JavaScript-загрузчик и Wasm. Выполните npm run build и npm run dev в окружении Emscripten. |
| F# | npm start собирает и запускает .NET 8 приложение. Для браузера установите локальный Fable и выполните npm run build:web. Команда build:ts создаёт TypeScript. |
| Kotlin | Kotlin/JVM и JDK нужны для npm start. Результат сборки находится в dist/game.jar. |
| AngelScript | PineappleScript запускает файл .as. В примере доступна функция print(int). |
| Lua | PineappleLua запускает файл .lua. Оба хоста входят в архивы Studio. |
| Ruby | npm start использует Ruby. Для mruby задайте PINEAPPLE_RUBY равным имени исполняемого файла. |
| Perl, PHP, Python | npm start использует установленный интерпретатор. Python-шаблон содержит функции on_load, on_tick и on_event для мода. |

Rust требует команды rustup target add wasm32-unknown-unknown. Для Fable выполните dotnet new tool-manifest, dotnet tool install fable и dotnet tool restore. Затем запускайте скрипты из каталога проекта.

PineappleCLI pal languages показывает типы пакетов. Команда pal init создаёт папку с manifest.json5, Code, Compiled, Assets, Lib, ASsembly и prefabs. Команды pal pack, pal inspect и pal unpack работают с соответствующим расширением или общим расширением .pineapple. Для JS и TS создаётся package.json, для TS также tsconfig.json. Сборку TS выполняет tsc после установки зависимостей.

Команда project validate go deno сообщает о несовместимости. Флаг --three проверяет совместимость с Three.js. Команда deps add с источником local копирует выбранный файл библиотеки в проект.

## MiniIDE и UI Layout

В Pineapple Tools вкладка MiniIDE открывает файлы проекта, сохраняет изменения и показывает подсвеченный предпросмотр. На Linux и macOS он также доступен во вкладке Code.

Во вкладке UI Layout добавляйте панели, кнопки, текст и изображения. Перетаскивание перемещает элементы, нижний правый угол меняет размер. Доступны привязки и размеры экрана для компьютера и телефона. Сохранение записывает assets/ui/menu.json и копию в public.

Игровой код может импортировать createUiRenderer и hitTestUi из src/pineapple-ui.js. Создайте рендерер с устройством и форматом surface, вызовите await renderer.update(layout, width, height, document.baseURI), затем renderer.render(pass) после сцены. При изменении размеров повторите update. hitTestUi принимает разметку, координаты указателя и размеры экрана. При завершении вызовите renderer.dispose(). Изображения указываются относительно базового URL проекта.

Экспериментальные функции hyperCube, rotatePlane, spin4, projectHyper и inHyperSlice находятся в pineapple-kit.js. Они предоставляют геометрию, вращения, проекцию и проверку среза. Полноценный 4D/5D-рендерер и физический движок пока отсутствуют.
