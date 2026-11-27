# LUMA STUDIO — Editor de video

Editor de escritorio en C++/Qt para organizar y editar videos y audio en varias pistas. FFmpeg procesa la línea de tiempo y genera el MP4 final.

## Funciones incluidas

- Biblioteca de medios con miniaturas de video y previsualización.
- Captura con cámara integrada/USB, filtros en vivo, fotos y grabación de video con micrófono; al terminar, el video se añade automáticamente a V1.
- Línea de tiempo con tres pistas de video y tres pistas de audio; arrastra los clips para cambiar su posición.
- Recorte de entrada y salida, división en el cabezal, reordenamiento y marcadores.
- Fundido, disolución y barrido; velocidad variable y congelado del último fotograma.
- Filtros, corrección de brillo/contraste/saturación, rotación, pantalla verde y estabilización.
- Fotogramas clave de zoom, posición y volumen entre inicio y final del clip.
- Música, narración, efectos de audio, fundidos de audio, títulos, subtítulos escritos o importados desde SRT y marca de agua.
- Deshacer/rehacer, guardar proyectos `.luma`, perfiles para YouTube, video vertical, cuadrado y 4K.
- Exportación H.264/AAC a MP4 con barra de progreso y cancelación.

## Requisitos en macOS

Se requiere el entorno Conda `visioncam`, Qt 6 con Widgets y Multimedia (6.8 o posterior), OpenCV, CMake, y los ejecutables `ffmpeg` y `ffprobe`.

En Terminal de VS Code:

```bash
conda activate visioncam
conda install -c conda-forge ffmpeg opencv
cmake -S . -B build -DCMAKE_PREFIX_PATH="$CONDA_PREFIX"
cmake --build build -j2
./build/LumaStudio.app/Contents/MacOS/LumaStudio
```

Si el proyecto ya tenía una carpeta `build` configurada para la app anterior, elimina solo esa carpeta desde Finder y vuelve a ejecutar los comandos de CMake.

## Uso básico

1. Para grabar desde LUMA, pulsa **Capturar con cámara** en la biblioteca, elige cámara y filtro, inicia cámara y graba. Al detener, el clip se agrega automáticamente a V1.
2. También puedes importar videos y audios existentes a la biblioteca.
3. Elige V1, V2, V3 o A1, A2, A3 en el inspector y añade medios a la línea de tiempo.
4. Arrastra clips para ubicarlos; selecciónalos para cambiar recorte, velocidad, efectos o volumen.
5. Añade títulos, subtítulos o una marca de agua; el botón de SRT crea un clip por cada entrada del archivo.
6. Elige un perfil y pulsa **Exportar video**.

La primera vez que grabes, macOS puede pedir permiso para usar la cámara y el micrófono; permite el acceso para grabar.

Atajos: espacio reproduce/pausa, Suprimir elimina el clip seleccionado, ⌘Z deshace, ⌘⇧Z rehace y ⌘S guarda el proyecto.
