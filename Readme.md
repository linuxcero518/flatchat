# flatchat

Cliente de escritorio nativo y ligero en **C++20** para Linux con **GTK 3** y **libcurl**, diseñado para conectarse a endpoints de chat compatibles con OpenAI (como Google AI Studio).

## Características

* **Interfaz nativa oscura en GTK 3:** Tema oscuro con panel lateral retráctil a la izquierda para historial y ajustes del cliente.
* **Historial persistente multi-conversación:** Guarda `conversations.json` y archivos `.jsonl` por conversación en disco, con generación automática de títulos tras el primer intercambio.
* **Ventana de contexto deslizante independiente:** Mantiene el historial completo en disco mientras controla el presupuesto de tokens en memoria (`max_context_tokens`, `reserved_output_tokens`, `per_message_overhead_tokens`).
* **Limitador de peticiones:** Controla el máximo de peticiones por minuto (`max_requests_per_min`).
* **Renderizado nativo de Markdown y código:** Muestra encabezados, listas, formato en línea y bloques de código mediante Pango y widgets GTK sin depender de motores web pesados.

## Dependencias

* Compilador compatible con C++20 (por ejemplo, GCC 16)
* CMake (3.16 o superior) y `pkg-config`
* `libgtk-3-dev`
* `libcurl4-openssl-dev`
* `nlohmann-json3-dev`

## Compilación y ejecución

```bash
mkdir -p build && cd build
cmake ..
cmake --build . -j$(nproc)
ctest --output-on-failure
./flatchat
```

## Configuración y almacenamiento

* **Archivo de configuración:** `~/.config/flatchat/config.json` (o `$XDG_CONFIG_HOME/flatchat/config.json`)
* **Carpeta de historial:** `~/.local/share/flatchat/` (o `$XDG_DATA_HOME/flatchat/`)

## Licencia

Este proyecto se distribuye bajo la licencia MIT. Consulta los términos completos en [https://opensource.org/license/mit](https://opensource.org/license/mit).
