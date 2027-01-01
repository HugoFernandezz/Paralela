# Registro de decisiones de diseño

Práctica final de Programación Paralela 2026/27: cálculo del gradiente y del Jacobiano de funciones polinómicas, en versión secuencial, OpenMP y CUDA.

Aquí queda cada decisión de diseño: qué había que decidir, qué opciones había, cuál se recomendó y cuál se eligió. El documento se actualiza al cerrar las decisiones de cada fase.

## Entorno

- Repositorio en luna: `/home/g15/Paralela` (usuario `g15`). Se compila y se ejecuta en `practicasPP-26-27/`.
- Comprobado en luna (fase A0): nvcc 12.6 (V12.6.85) en `/usr/local/cuda/bin/nvcc`, driver 535.288.01 y GPU NVIDIA GeForce RTX 2080 Ti.
- La plantilla compila con `-O2 -Wall`: sale solo con avisos, sin errores, y se ejecuta en los modos 0 y 1.

## Resumen

| # | Fase | Decisión | Elegida |
|---|------|----------|---------|
| 1 | A0 | Nivel de optimización al compilar | B: `-O2` en g++ y nvcc |
| 2 | A0 | Idioma de los identificadores nuevos | A: español |
| 3 | A1 | Formato de los ficheros de entrada | B: numérico estructurado |
| 4 | A1 | Estructura del polinomio en memoria | B: struct de arrays densos |
| 5 | A1 | Tipo numérico (`type_data`) | A: `float` (repetir con `double` al final) |
| 6 | A1 | Tamaño del problema | C: P puntos × N variables × M monomios |
| 7 | A1 | Sistemas de ecuaciones | A: diseño para K funciones desde el principio |
| 8 | A2 | Cómo se guarda el gradiente o Jacobiano (pasos 1 y 2) | A: explícito, en otro `Polinomios` con K·N polinomios |
| 9 | A3 | Cálculo de las potencias xᵉ | A: multiplicación repetida |
| 10 | A3 | Orden de los bucles del paso 3 | A: punto → derivada → monomio |
| 11 | A4 | Dónde vive el generador de casos | A: opción `-g` del ejecutable, genera en memoria |
| 12 | A4 | Repeticiones y CSV | A: una fila por ejecución, el script repite |
| 13 | A5 | Términos semejantes en la entrada | B: agruparlos al leer un fichero |
| 14 | A5 | Derivación lenta (acceso con salto N) | A: recorrer `exp` por filas |
| 15 | B1 | Qué bucle se paraleliza en OpenMP | A: el de puntos |
| 16 | B1 | Reparto de iteraciones (`schedule`) | C: `schedule(runtime)`, con `static` por defecto en los barridos |
| 17 | B1 | Cómo se programa el anidado y `collapse` | B: tres funciones cortas |
| 18 | B1 | Colocación de los hilos en el barrido de 1 a 12 | A: `close` (y comparar con `spread` y sin fijar) |
| 19 | B2 | Qué calcula cada hilo de la GPU | B: un par punto-derivada |
| 20 | B2 | Qué tienen en común los hilos vecinos | A: el punto (`p = id / D`, `d = id % D`) |
| 21 | B2 | Dónde están los datos dentro de la GPU | A: todo en memoria global |
| 22 | B2 | Qué incluye el tiempo total de la GPU | A: todo menos la inicialización, que se mide aparte |
| 23 | B2-opt | Qué se hace después de B2 | A: optimizar el kernel, una mejora cada vez, y después B3 |
| 24 | B2-opt | Exponentes de 1 byte | C: no hacerlo, cerrar B2-opt y pasar a B3 |
| 25 | B3 | Cómo se reparten las K funciones de un sistema | A: todas las derivadas juntas, `d = k*N + j` |
| 26 | B3 | Qué se mide en los sistemas | C: mismo trabajo total y sistema creciente |

---

## Decisión 1. Nivel de optimización al compilar (fase A0)

**Contexto.** La plantilla compila con `-O0`. En nvcc, `-O` solo afecta al código de la CPU: los kernels de la GPU se optimizan siempre. Por eso, con `-O0` se compara una CPU sin optimizar contra una GPU optimizada, y el resultado queda sesgado a favor de la GPU.

**Opciones.**
- **A. Mantener `-O0`, como la plantilla.** Es lo que dio el profesor, pero la CPU va artificialmente lenta y las conclusiones son discutibles.
- **B. `-O2` en g++ y nvcc.** Es la optimización estándar: tiempos realistas y comparación justa. En gcc 11, `-O2` no vectoriza automáticamente, así que el código hace lo que se lee.
- **C. `-O3 -march=native`.** Añade la vectorización con AVX2. Da el máximo rendimiento de la CPU, pero introduce un efecto más (SIMD) que hay que saber explicar.

**Recomendada:** B. **Elegida: B.**

**Además:** se sustituye `-w` (oculta todos los avisos) por `-Wall`, para ver los avisos del compilador. nvcc no admite `-Wall` directamente, así que en el `.cu` se pasa al compilador de la CPU con `-Xcompiler -Wall`.

**Aplicado en el Makefile (fase A0).** Ojo: las reglas del Makefile no dependen de los `.h`. Si se cambia una cabecera (por ejemplo `type.h`), hay que hacer `make clean` antes de `make`.

---

## Decisión 2. Idioma de los identificadores nuevos (fase A0)

**Opciones.**
- **A. Español** (`evaluar_gradiente`, `num_monomios`). Encaja con los `ejecucion_CPU/OMP/GPU` de la plantilla.
- **B. Inglés.**

**Recomendada:** A. **Elegida: A.** Los comentarios van en español en cualquier caso.

---

## Decisión 3. Formato de los ficheros de entrada (fase A1)

**Opciones.**
- **A. Texto como el del enunciado** (`3*x*y + 4*y*z + 2*x + 5`).
  - A favor: se lee y se escribe a mano fácilmente.
  - En contra: hace falta un analizador de texto de unas 100 a 150 líneas, ajeno a la asignatura, y un polinomio grande en una sola línea supera el `MAX_LINE` de la plantilla.
- **B. Numérico estructurado.** Una cabecera con los tamaños y una línea por monomio: `coef e1 e2 … eN`.
  - A favor: se lee con `fscanf` en pocas líneas y el generador de casos es trivial.
  - En contra: con N grande no se puede leer a simple vista.

**Recomendada:** B. **Elegida: B.**

**Consecuencias.**
- El programa imprime los pasos 1 y 2 en notación legible (`∂f/∂x = 3·y + 2`). Así se cumple el requisito del enunciado de poder comprobarlos a mano.
- Por la decisión 7, la cabecera incluye el número de funciones K.

**Formato exacto (fijado en A1).** Un único fichero con las funciones y los puntos. Los datos se separan con espacios o saltos de línea, y `#` empieza un comentario hasta el final de la línea.

```
N K                  número de variables y de funciones
M_1 ... M_K          número de monomios de cada función
coef e_1 ... e_N     un monomio por línea: primero los M_1 de f1, después los de f2...
P                    número de puntos
x_1 ... x_N          un punto por línea
```

- Se lee dato a dato con `fscanf`, sin búfer de línea, así que no hay límite de longitud de línea (el `MAX_LINE` de la plantilla no se usa).
- Todos los números de monomios van en la cabecera para poder reservar la memoria de una vez, sin `realloc`.
- Si falta un dato, sobra alguno al final o un recuento es inválido, el programa termina con un mensaje que dice qué dato esperaba.
- Ejemplos: `casos/enunciado.txt` y `casos/prueba_lectura.txt`.

---

## Decisión 4. Estructura del polinomio en memoria (fase A1)

**Opciones.**
- **A. Array de structs con un `malloc` por monomio:** `struct Monomio { type_data coef; int *exp; }`.
  - A favor: es intuitiva.
  - En contra: para llevarla a la GPU hay que copiar puntero a puntero, lo que es lento y propenso a errores.
- **B. Struct de arrays densos:** `coef[M]` y `exp[M*N]`, con una fila de N exponentes por monomio, en bloques contiguos.
  - A favor: pasa a la GPU con pocos `cudaMemcpy` y los accesos son regulares.
  - En contra: también guarda los exponentes que valen 0.
- **C. Disperso, al estilo CSR:** solo los pares (variable, exponente) distintos de 0, con un índice de inicio por monomio.
  - A favor: ocupa lo justo.
  - En contra: los monomios tienen longitudes distintas, el reparto entre hilos queda desequilibrado y el código es más difícil de explicar.

**Recomendada:** B. **Elegida: B.**

**Consecuencia, junto con la decisión 7 (confirmada en A1).** Todas las funciones del sistema se guardan juntas:
- `coef[M_total]`;
- `exp[M_total * N]`;
- `inicio[K + 1]`, que indica dónde empieza cada función.

Así el sistema completo pasa a la GPU con tres copias, sin punteros anidados.

**Implementación (A1).** En `definitions.h`:
- `Polinomios`: N, K, M_total, `inicio`, `coef` y `exp` (exponentes de tipo `int`). Se llama así y no "Sistema" porque la misma estructura servirá en A2 para guardar las derivadas parciales.
- `Puntos`: P, N y `coord[P * N]`.

---

## Decisión 5. Tipo numérico, `type_data` en `type.h` (fase A1)

**Contexto.** La RTX 2080 Ti de luna calcula unas 32 veces más lento en `double` que en `float`.

**Opciones.**
- **A. `float`, como la plantilla.**
  - A favor: la GPU rinde al máximo.
  - En contra: unas 7 cifras significativas, así que con M grande se acumulan errores de redondeo. Hace falta una tolerancia de validación de alrededor de 1e-4 y valores moderados en los puntos para que las potencias no se desborden.
- **B. `double`.**
  - A favor: unas 15 cifras y validación casi exacta.
  - En contra: la GPU queda muy penalizada.

**Recomendada:** A. **Elegida: A.**

**Pendiente:** al final, recompilar con `double` y repetir las mediciones para comparar el efecto en la CPU y en la GPU. Ver la sección de pendientes.

---

## Decisión 6. Qué se hace crecer como "tamaño del problema" (fase A1)

**Contexto.** Un gradiente en un solo punto con pocas variables no da trabajo suficiente para paralelizar.

**Opciones.**
- **A. Un punto, con N y M grandes.**
  - A favor: es fiel al enunciado y obliga a hacer reducciones sobre los monomios.
  - En contra: con un único punto la GPU tiene poco trabajo.
- **B. Muchos puntos P con un polinomio moderado.**
  - A favor: cada punto es independiente, ideal para la GPU.
  - En contra: deja poco que analizar en paralelismo anidado y en reducciones.
- **C. Los tres parámetros: P puntos, N variables y M monomios.**
  - A favor: cuesta solo un bucle más, con P = 1 equivale a A, y permite estudiar el anidamiento variables × puntos que pide el estudio de OpenMP.

**Recomendada:** C. **Elegida: C.**

---

## Decisión 7. Sistemas de ecuaciones (fase A1)

**Opciones.**
- **A. Diseñar todo desde el principio para sistemas de K funciones**, tratando una función suelta como K = 1.
  - A favor: un único camino de código desde el principio y nada que reestructurar en A5.
  - En contra: las estructuras son un poco más generales desde el primer día.
- **B. Empezar con una sola función y ampliar en A5.**
  - A favor: no se generaliza antes de tiempo, y el Jacobiano son K gradientes, que se añaden con un bucle.
  - En contra: hay que adaptar las estructuras en A5.

**Recomendada:** B. **Elegida: A.**

**Consecuencias.**
- El gradiente de una función es el caso K = 1 del Jacobiano.
- Las estructuras y el formato de entrada incluyen K desde la fase A1.

---

## Decisión 8. Cómo se guarda el gradiente o Jacobiano, resultado de los pasos 1 y 2 (fase A2)

**Contexto.** La regla del paso 1 es ∂/∂xⱼ (c·xᵃ) = (c·aⱼ)·x^(a−eⱼ) si aⱼ > 0, y 0 en otro caso. Lo que hay que decidir es si su resultado se guarda o no. De eso dependen tres cosas: cuánta memoria cuesta, qué evalúa el paso 3 y lo fiel que queda la implementación al "seguimiento estricto del método" que exige el enunciado.

Derivar nunca produce términos semejantes: si a ≠ b, entonces a−eⱼ ≠ b−eⱼ. Por eso no hace falta agrupar nada después de derivar.

Para comparar memoria se usa este ejemplo: N = 1000, M = 10⁴ y s = 5 variables por monomio de media. Los exponentes de f ocupan 40 MB.

**Opciones.**
- **A. Explícito.** Otro `Polinomios` con K·N polinomios: ∂fₖ/∂xⱼ va en la posición k·N + j, con sus propios coeficientes y exponentes.
  - A favor: es el método literal, porque el paso 3 evalúa lo que produjo el paso 2. Usa la misma estructura y la misma rutina que f. Es lo más fácil de imprimir y explicar, y pasa a la GPU con tres copias.
  - En contra: ocupa s veces lo que f (200 MB más en el ejemplo). Si cada monomio usara todas las variables (s = N), ocuparía N veces más: 40 GB.
- **B. Implícito.** No se guarda nada: el paso 3 aplica la regla al vuelo sobre los monomios de f.
  - A favor: no ocupa memoria extra y admite un algoritmo más rápido. Con productos parciales por la izquierda y por la derecha cuesta M·N por punto en lugar de s·M·N.
  - En contra: los pasos 1 y 2 solo existirían al imprimir, lo que es un riesgo frente a las instrucciones metodológicas obligatorias. Además, en la versión rápida varios monomios suman en la misma derivada, lo que causa condiciones de carrera.
- **C. Híbrido.** Por cada monomio derivado se guarda el coeficiente c·aⱼ y el índice del monomio de f del que viene.
  - A favor: ocupa poco (unos 0,6 MB en el ejemplo).
  - En contra: el gradiente queda guardado solo a medias, los accesos son indirectos e irregulares y es lo más difícil de explicar.

**Recomendada:** A. **Elegida: A.**

**Consecuencias.**
- La derivación se ejecuta una sola vez, en `derivar()` de `fichero_common.cpp`, y se mide aparte. Es la parte secuencial común a las tres versiones (entra en el análisis de Amdahl).
- La estructura se construye en dos pasadas. Primero se cuentan los monomios de cada derivada y se calculan las sumas acumuladas en `inicio`. Después se rellenan los coeficientes y los exponentes. Los monomios derivados conservan el orden que tenían en f.
- La fila k del Jacobiano son los polinomios k·N … k·N + N−1. Con K = 1 es el gradiente.
- El generador de A4 tendrá que crear monomios con pocas variables cuando N sea grande. El programa imprime cuánto ocupan las derivadas para poder dimensionar los casos.
- La opción B queda como candidata para B2-opt ("replantear el problema a nivel algorítmico"), medida contra A.

---

## Detalles menores de A2

- **Impresión de los pasos 1 y 2 (con `-d`), como en el enunciado:**
  - `∂f/∂x = ∂/∂x(3*x*y + 4*y*z + 2*x + 5) = 3*y + 0 + 2 + 0 = 3*y + 2`
  - `∇f = (∂f/∂x, ∂f/∂y, ∂f/∂z) = (3*y + 2, 3*x + 4*z, 4*y)`
  - Con varias funciones se escribe `∂f1/∂x1` y hay una línea `∇fk` por cada fila del Jacobiano.
- **Términos de la derivada.** La derivada de cada monomio por separado (la parte `3*y + 0 + 2 + 0`) se imprime a partir de la estructura derivada, no se recalcula al imprimir.
- **Derivada nula.** Una derivada sin monomios se imprime como `0`.

---

## Decisión 9. Cómo se calculan las potencias xᵉ al evaluar un monomio (fase A3)

**Contexto.** Es la operación más repetida del paso 3. Además decide si la CPU y la GPU hacen exactamente las mismas operaciones, lo que afecta a la validación.

**Opciones.**
- **A. Multiplicación repetida**, sin hacer nada para los exponentes 0.
  - A favor: es lo más simple, rápido con exponentes pequeños y se escribe igual en la CPU y en la GPU.
  - En contra: el coste crece con el exponente.
- **B. `pow()` / `powf()`.**
  - A favor: el coste no depende del exponente.
  - En contra: cada llamada cuesta decenas de ciclos. En la GPU se calcula con logaritmo y exponencial (`powf(3, 2)` puede dar 8,999999), así que la CPU y la GPU diferirían más.
- **C. Tabla de potencias por punto.**
  - A favor: no se repiten multiplicaciones.
  - En contra: necesita memoria auxiliar por punto y por hilo, que en CUDA acaba en memoria local, que es lenta. Además es más código.

**Recomendada:** A. **Elegida: A.**

**Consecuencias.**
- `valor_monomio()` es `static inline` en `fichero_common.h`, para que el compilador la integre en el bucle tanto en la versión secuencial como en la OpenMP.
- El generador de A4 usará exponentes pequeños, también para que las potencias no desborden un `float`.

---

## Decisión 10. Orden de los bucles del paso 3 (fase A3)

**Contexto.** La versión OpenMP será una copia de esta función con directivas. Además, el orden de los bucles decide si el gradiente se lee de memoria una vez o P veces.

**Opciones.**
- **A. Punto → derivada → monomio:** para cada punto se evalúa el gradiente entero.
  - A favor: traduce directamente el método, cada resultado lo calcula una sola acumulación escalar, y el anidamiento puntos × derivadas sale directamente.
  - En contra: el gradiente se recorre entero para cada punto. Si no cabe en la caché (15 MB de L3 por socket), el cálculo queda limitado por el ancho de banda de memoria.
- **B. Derivada → monomio → punto:** cada monomio se lee una vez y se aplica a todos los puntos.
  - A favor: el gradiente se lee una sola vez.
  - En contra: ahora son los puntos los que se releen, y el código se aleja del método. Además, repartir los monomios entre hilos exige reducir sobre arrays.

**Recomendada:** A. **Elegida: A.**

**Consecuencias.**
- Que el cálculo se vuelva limitado por memoria con gradientes grandes es material para el análisis de B1 (memoria frente a cómputo).
- El intercambio de bucles o el *tiling* quedan como optimización medible para más adelante.

---

## Decisión 11. Dónde vive el generador de casos (fase A4)

**Contexto.** El generador fija cómo se lanzan todos los barridos y si los casos grandes pasan por el disco.

**Opciones.**
- **A. Opción `-g` del ejecutable que genera el caso en memoria**, sin fichero de por medio.
  - A favor: no hay ficheros enormes. Con la misma semilla, la CPU y la GPU calculan exactamente los mismos datos, y los barridos solo cambian argumentos.
  - En contra: el caso no queda guardado (con `-d` se puede imprimir si es pequeño).
- **B. Opción que escribe el caso en un fichero**, que después se lee con `-f`.
  - A favor: un único camino de entrada, y los casos se pueden inspeccionar.
  - En contra: con N = 1000 y M = 10⁴ son unos 10⁷ números, decenas de MB de texto que tardan segundos en leerse.
- **C. Otro programa del Makefile** que escribe ficheros.
  - Lo mismo que B, y además un segundo ejecutable.

**Recomendada:** A. **Elegida: A.**

---

## Decisión 12. Repeticiones y CSV (fase A4)

**Opciones.**
- **A. El script repite.** Cada ejecución del programa añade una fila al CSV (`-c fichero.csv`), y el script lanza cada configuración varias veces (5 por defecto). La mediana se calcula después.
  - A favor: cada medida es un proceso independiente, se conservan los datos en bruto y se ve la dispersión. En CUDA, la inicialización del contexto se mide igual en cada ejecución.
  - En contra: la generación y la derivación se repiten en cada ejecución, aunque no se miden en el paso 3.
- **B. El programa repite internamente** y escribe la mediana.
  - A favor: se genera y se deriva una sola vez.
  - En contra: tras la primera repetición la caché ya está caliente, así que la primera mide algo distinto de las demás. Además se pierden las medidas individuales.

**Recomendada:** A. **Elegida: A.**

---

## Detalles menores de A4

- **Opción `-g N,K,M,P,s,semilla`**: N variables, K funciones, M monomios por función, P puntos y s variables por monomio. Se añade K respecto a lo propuesto, para poder usar el generador en A5 y B3. Las mediciones de A4, B1 y B2 se hacen con K = 1.
- **Generador.**
  - Cada monomio tiene exactamente s variables distintas, elegidas con un Fisher-Yates parcial, con exponentes entre 1 y 3.
  - Los coeficientes y las coordenadas son uniformes en [−1, 1].
  - Usa `srand(semilla)` y `rand()`: en luna da los mismos datos con la misma semilla.
- **Fichero CSV** (`-c FICHERO`). Una fila por ejecución, con cabecera si el fichero no existe. Columnas:
  - `entrada`: el nombre del fichero, o `generado`;
  - `modo`, `hilos`, `bloque`;
  - `N`, `K`, `M` (total de monomios de la entrada), `P`;
  - `s`, `semilla` (vacías con `-f`);
  - `monomios_gradiente`;
  - `t_entrada`, `t_derivacion`, `t_paso3` (en segundos).
- **Resultados y script.** Los CSV van a `practicasPP-26-27/resultados/`. Los barridos están en `example_run.sh`, que se ejecuta como `./example_run.sh <barrido>`.

---

## Decisión 13. Términos semejantes en la entrada (fase A5)

**Contexto.** En el sistema del enunciado, la segunda ecuación contiene "2x" dos veces. El resultado numérico es el mismo se agrupen o no (2 + 2 = 4), pero cambia lo que se imprime en los pasos 1 y 2.

**Opciones.**
- **A. Dejarlos como están escritos.**
  - A favor: no hace falta código.
  - En contra: el paso 1 imprimiría `= 2 + 2` como derivada "simplificada".
- **B. Agruparlos al leer un fichero.** Se suman los coeficientes de los monomios con los mismos exponentes dentro de cada función, y se quitan los que quedan a 0.
  - A favor: la entrada queda simplificada y se conserva el orden en que estaban escritos los monomios.
  - En contra: cuesta O(M²·N) por función, así que no se aplica al generador.
- **C. Escribir el fichero ya agrupado a mano.**
  - A favor: no hace falta código.
  - En contra: esquiva la cuestión.

**Recomendada:** B. **Elegida: B.**

**Consecuencias.**
- `agrupar_terminos_semejantes()` se llama en `leer_entrada()` y compacta los arrays en el sitio. Si agrupa o anula algún monomio, el programa lo avisa.
- Si todos los monomios de una función se anulan, la función queda nula y se imprime como `0`.
- **Por qué no se aplica al generador.** Con N grande es muy improbable que se repita un monomio. Comparar todos los pares de 10⁴ monomios con N = 1000 costaría unas 5·10¹⁰ operaciones. Y aunque se repitiera alguno, el resultado numérico sería el mismo.

---

## Decisión 14. Derivación lenta en el caso grande (fase A5)

**Contexto.** `derivar()` recorría `f->exp` con el bucle de variables por fuera y el de monomios por dentro, es decir, saltando de N en N. Tardaba 0,45 s en el caso grande. Es la parte secuencial: con el 8 % del tiempo total, el speedup total con 12 hilos no pasaría de 6,4 (ley de Amdahl).

**Opciones.**
- **A. Recorrer `exp` por filas** (cada monomio y, dentro, sus N variables), con un array de K·N cursores que indica dónde escribir el siguiente monomio de cada derivada.
- **B. Dejarla y explicarlo en el análisis.**

**Recomendada:** A. **Elegida: A.**

**Consecuencias.** Los monomios de cada derivada siguen en el orden de f, así que la impresión del paso 1 no cambia. Se revalida comparando la salida de un caso generado antes y después del cambio.

---

## Detalles menores de A5

- **El sistema del enunciado** está en `casos/sistema_enunciado.txt`. Cada función se escribe como el lado izquierdo menos el derecho, y la constante resultante no afecta al Jacobiano. El Jacobiano y los resultados del paso 3 esperados están calculados a mano en los comentarios.
- **Imprecisiones del enunciado que afectan aquí.**
  - El objetivo habla de "resolver sistemas de ecuaciones lineales", pero lo que se pide es el Jacobiano, y además las ecuaciones no son lineales.
  - El texto llama 1.1.3 al apartado que en el documento es 2.1.3.
- **Barrido `referencia_sistemas`** en `example_run.sh`: el tamaño mediano con K = 4 y P = 250, que da el mismo trabajo que K = 1 con P = 1000.

---

## Decisión 15. Qué bucle se paraleliza en OpenMP (fase B1)

**Contexto.** El paso 3 tiene tres bucles: puntos → derivadas → monomios.

**Opciones.**
- **A. Puntos.** Cada hilo calcula filas completas de `resultado`.
  - A favor: los hilos se crean una sola vez, todos los puntos cuestan lo mismo y no hay condiciones de carrera.
  - En contra: con P = 1 no hay paralelismo. Con P = 100 y 12 hilos, alguno calcula 9 puntos, así que el speedup no pasa de 100/9 ≈ 11,1.
- **B. Derivadas.**
  - A favor: funciona con P = 1 y tampoco hay carreras.
  - En contra: se abre una región paralela por punto, y las derivadas tienen distinto número de monomios.
- **C. Monomios, con `reduction(+:suma)`.**
  - A favor: es el ejemplo clásico de reducción.
  - En contra: son unos 40 monomios por derivada (entre 9 y 52 µs), un trabajo comparable al coste de crear y sincronizar los hilos. Además cambia el orden de las sumas y, con él, el redondeo.

**Recomendada:** A. **Elegida: A.**

**Consecuencias.** Cada suma la hace un solo hilo y en el mismo orden que en la versión secuencial, así que el resultado debería ser idéntico. La opción B se mide igualmente como anidado 1×12.

---

## Decisión 16. Reparto de iteraciones (fase B1)

**Opciones.**
- **A. `static` fijo.** Casi sin coste y adecuado si todas las iteraciones cuestan igual, pero no se demuestra con datos.
- **B. `dynamic` fijo.** Compensa si el coste es desigual; aquí solo añade sincronización y empeora la localidad.
- **C. `schedule(runtime)`.** El reparto se elige con `OMP_SCHEDULE`, sin recompilar. Hay que fijar siempre la variable: si falta, g++ usa `dynamic,1`.

**Recomendada:** C. **Elegida: C.** Todos los barridos usan `static`, salvo `omp_reparto`, que compara `static`, `dynamic` y `guided`.

---

## Decisión 17. Cómo se programa el anidado y `collapse` (fase B1)

**Opciones.**
- **A. Una función con `if`** según la variante. Menos funciones, pero mezcla tres esquemas.
- **B. Tres funciones cortas:** `ejecucion_OMP`, `ejecucion_OMP_anidado` y `ejecucion_OMP_collapse`. Cada una se compara línea a línea con la secuencial, a costa de repetir el cálculo.
- **C. Solo la anidada**, con 12×1 como caso de un nivel. La versión simple pagaría el coste de la segunda región.

**Recomendada:** B. **Elegida: B.**

**Consecuencias.** Se eligen con `-t 12`, `-t 3x4` y `-t 12 -u`. En el caso grande, `collapse` reparte 100 000 iteraciones en lugar de 100, así que evita el límite de 11,1 de la decisión 15.

---

## Decisión 18. Colocación de los hilos (fase B1)

**Contexto.** luna tiene dos sockets de 6 núcleos, cada uno con su memoria y su L3. Linux coloca cada página en el nodo del hilo que la escribe primero, y `derivar()` es secuencial: el gradiente quedará normalmente en un solo nodo.

**Opciones para el barrido de 1 a 12 hilos.**
- **A. `close`.** Llena un socket y después el otro: la curva muestra qué pasa al pasar de 6 a 7 hilos.
- **B. `spread`.** Alterna sockets desde 2 hilos. Aprovecha antes las dos L3, pero mezcla el escalado con el efecto NUMA.
- **C. Sin fijar.** Decide Linux, con más variación entre medidas.

**Recomendada:** A. **Elegida: A.** El barrido `omp_afinidad` compara las tres con 2, 4, 6, 8 y 12 hilos.

---

## Detalles menores de B1

- **Validación (`-r`).** Ejecuta también la versión secuencial, después de la medida, y compara. El error es |a − b| / max(|a|, 1), con tolerancia 1e-4. Si falla, el programa termina con código 1. Servirá igual para CUDA.
- **CSV.** Columnas nuevas al final: `variante`, `reparto`, `lugares` y `afinidad`. En el anidado, `hilos` es el total (externos × internos). Las comas de las variables de OpenMP se escriben como `:`.
- **Barridos.** `omp_hilos`, `omp_reparto`, `omp_anidado` y `omp_afinidad`. Cada uno mide también la versión secuencial, y el speedup se calcula contra ella.
- **Alineación del código (Makefile).** Las versiones de CPU se compilan con `-falign-functions=64 -falign-loops=32`.
  - Al añadir OpenMP, la versión secuencial pasó de 0,874 s a 1,047 s en el caso pequeño sin haber cambiado: `objdump` da el mismo código máquina, pero en otra dirección del ejecutable. Con esa referencia salían speedups falsos de 14 con 12 hilos.
  - Con el código alineado, la secuencial, la de un nivel, la anidada 1×1 y `collapse` tardan lo mismo con un hilo (1,084 s con N = 300, M = 3000, P = 200; sin alinear, entre 1,08 s y 1,20 s).
- **Afinidad del anidado.** `OMP_PROC_BIND=spread,close`: separa los hilos externos y coloca junto a cada uno su equipo interno.

---

## Resultados de B1 (OpenMP en luna)

Medianas de 5 repeticiones con el código alineado. Datos completos en `resultados/omp_*.csv`.

**Escalado** (un nivel, `static`, `close`; speedup contra la versión secuencial):

| Tamaño | Secuencial | 6 hilos | 12 hilos | Speedup con 12 | Eficiencia |
|---|---|---|---|---|---|
| Pequeño | 0,896 s | 0,152 s | 0,077 s | 11,7 | 97 % |
| Mediano | 5,419 s | 0,920 s | 0,465 s | 11,6 | 97 % |
| Grande | 5,163 s | 0,903 s | 0,489 s | 10,6 | 88 % |

- **Caso grande.** Con P = 100 y 12 hilos, alguno calcula 9 puntos, así que el máximo es 11,1. Eso explica que apenas mejore de 10 a 11 hilos (con ambos, el que más tiene calcula 10 puntos).
  - No es el único límite: `collapse` elimina ese desequilibrio y solo llega a 10,7. Falta un 11 % para el ideal cuya causa no se ha medido; el acceso a memoria es el candidato, porque los 160 MB no caben en caché.
- **Amdahl.** Contando la derivación (0,160 s, el 3 % del total), el speedup del caso grande es 8,2. El máximo teórico con 12 hilos es 9,0.
- **`schedule`.** `static`, `dynamic` y `guided` difieren menos de un 2 %: todos los puntos cuestan lo mismo.
- **Afinidad.** Con 2 hilos en el caso grande, `spread` tarda un 4 % más que `close`, lo que apunta a memoria remota. Con 12 hilos no hay diferencias claras.
- **Ruido.** Con 12 hilos, `close` y `spread` los colocan igual. Entre barridos, la misma configuración ha variado hasta un 3 %: no se interpretan diferencias menores.

**12 hilos repartidos de distintas formas** (speedup):

| Tamaño | 1 nivel | `collapse` | 6×2 | 4×3 | 3×4 | 2×6 | 1×12 |
|---|---|---|---|---|---|---|---|
| Pequeño | 11,7 | 11,9 | 7,6 | 7,1 | 5,7 | 3,2 | 1,3 |
| Mediano | 11,6 | 11,9 | 8,4 | 8,2 | 7,7 | 6,7 | 4,1 |
| Grande | 10,6 | 10,7 | 8,0 | 8,0 | 7,9 | 7,8 | 7,0 |

- **El anidado siempre pierde**, y más cuantos más hilos internos: abre y cierra un equipo por punto.
- **La frecuencia es parte de la causa.** El gobernador es `schedutil`, entre 1,2 y 1,7 GHz. Medida durante la ejecución (N = 1000, P = 1000):
  - un nivel: los 12 núcleos a 1,7 GHz;
  - 6×2: tres núcleos entre 1,4 y 1,6 GHz;
  - 1×12: seis núcleos entre 1,2 y 1,3 GHz, y otro a 1,46 GHz.
  - Interpretación: los hilos internos viven poco y Linux no llega a subir la frecuencia de su núcleo. El resto de la pérdida sería el coste de crear y sincronizar los equipos; no se ha medido por separado.
- **Conclusión.** Paralelizar el bucle externo es lo mejor si hay bastantes puntos. El interno solo tiene sentido con menos puntos que hilos, y `collapse` cubre los dos casos.

---

## Decisión 19. Qué calcula cada hilo de la GPU (fase B2)

**Opciones.**
- **A. Un punto.** Como OpenMP de un nivel. En el caso grande solo habría 100 hilos para los 4352 núcleos de la GPU.
- **B. Un par punto-derivada.** Como `collapse`: 100 000 hilos en el caso grande, sin carreras ni sincronización. Los hilos de un bloque terminan a destiempo si sus derivadas tienen distinto número de monomios.
- **C. Un monomio**, con un bloque por par y una reducción. Con unos 40 monomios por derivada, los bloques grandes quedan casi vacíos, y cambia el orden de las sumas.

**Recomendada:** B. **Elegida: B.**

---

## Decisión 20. Qué tienen en común los hilos vecinos (fase B2)

**Opciones.**
- **A. El punto:** `p = id / D; d = id % D`, el orden de `collapse`. Cada hilo lee monomios distintos: accesos a `exp` dispersos y más divergencia.
- **B. La derivada:** `d = id / P; p = id % P`. Los vecinos leen los mismos monomios y hacen las mismas operaciones. A cambio, leen coordenadas separadas N posiciones.

**Recomendada:** A, y medir B como primera optimización de B2-opt. **Elegida: A.**

---

## Decisión 21. Dónde están los datos dentro de la GPU (fase B2)

**Opciones.**
- **A. Todo en memoria global.** Lo más simple; las cachés de la GPU ayudan con los datos repetidos.
- **B. Coordenadas del punto en memoria compartida.** Cada bloque copia las de su punto (4 KB con N = 1000). Exige que todo el bloque trabaje en el mismo punto, y una barrera.

**Recomendada:** A, y dejar B para B2-opt (es el *tiling* que sugiere el enunciado). **Elegida: A.**

---

## Decisión 22. Qué incluye el tiempo total de la GPU (fase B2)

**Contexto.** La primera llamada a CUDA crea el contexto, y eso puede tardar más que el propio cálculo.

**Opciones.**
- **A. Medir la inicialización aparte.** El total incluye reservas, copias, kernel y liberación.
- **B. Incluirla en el total.** Es lo que espera el usuario en una sola ejecución, pero taparía el resto en los casos pequeños.

**Recomendada:** A. **Elegida: A.** Tiene su propia columna en el CSV, y hay que mencionarla en las conclusiones.

---

## Detalles menores de B2

- **Memoria.** `cudaMalloc`, `cudaMemcpy` y `cudaFree`. La macro `COMPROBAR` revisa cada llamada y dice cuál ha fallado.
- **Código común.** `valor_monomio()` es la misma función en las tres versiones. La macro `CPU_Y_GPU` añade `__host__ __device__` solo cuando compila nvcc.
- **Carga del kernel.** CUDA puede retrasarla hasta el primer uso. `inicializar_GPU()` lanza el kernel una vez con 0 puntos para que no se cuente como cálculo.
- **Desglose.** Las copias y el kernel se miden con eventos CUDA; el total, con `wtime()`. La diferencia son las reservas y liberaciones.
- **CSV.** Columnas nuevas al final: `t_inicializacion`, `t_cpu_gpu`, `t_kernel` y `t_gpu_cpu`. En el modo GPU, `t_paso3` es el total sin la inicialización.
- **Barridos.** `gpu_bloques` (de 32 a 1024 hilos por bloque, tres tamaños) y `gpu_puntos` (de 1 a 10 000 puntos, frente a la versión secuencial y a `collapse` con 12 hilos).

---

## Resultados de B2 (CUDA en luna)

Medianas de 5 repeticiones. Datos completos en `resultados/gpu_*.csv`. El total no incluye la inicialización (decisión 22).

**Validación.** 0 valores distintos respecto a la versión secuencial en los 4 casos hechos a mano, en los generados (K = 1 y 4, P = 7 y 50, bloques de 32, 100, 256 y 1024) y en el caso grande.

**Desglose con bloques de 32 hilos:**

| Tamaño | CPU→GPU | Kernel | GPU→CPU | Reservas y resto | Total | Speedup | Frente a OpenMP (12 hilos) |
|---|---|---|---|---|---|---|---|
| Pequeño | 0,5 ms | 6,5 ms | 0,5 ms | 0,6 ms | 8,0 ms | 112 | 9,5 |
| Mediano | 2,7 ms | 60,9 ms | 1,4 ms | 1,2 ms | 66,1 ms | 82 | 7,0 |
| Grande | 24,5 ms | 95,7 ms | 0,5 ms | 1,9 ms | 122,5 ms | 42 | 4,0 |

**Tiempo del kernel según el bloque (ms):**

| Tamaño | 32 | 64 | 128 | 256 | 512 | 1024 |
|---|---|---|---|---|---|---|
| Pequeño | 6,5 | 6,9 | 7,3 | 6,8 | 5,6 | 6,2 |
| Mediano | 60,9 | 75,2 | 83,4 | 78,4 | 70,3 | 70,8 |
| Grande | 95,7 | 435,9 | 449,9 | 317,5 | 378,3 | 317,7 |

- **Tamaño de bloque.** 32 es el mejor en los casos mediano y grande; en el pequeño gana 512. En el grande, los demás bloques tardan entre 3,3 y 4,7 veces más. Hay hasta un 37 % de dispersión entre repeticiones, así que las diferencias pequeñas no son concluyentes. **La causa de la diferencia en el caso grande no está comprobada**; la hipótesis es el acceso a memoria (160 MB de gradiente, con hilos vecinos que leen monomios distintos).
- **Transferencias.** En el caso grande, copiar los 160 MB del gradiente es el 20 % del total (unos 6,5 GB/s). En los demás casos pesan menos del 12 %.
- **Número de puntos** (N = 300, M = 3000, bloques de 256):

| P | Secuencial | OpenMP (`collapse`, 12 hilos) | GPU | Speedup de la GPU |
|---|---|---|---|---|
| 1 | 6,8 ms | 1,4 ms | 7,7 ms | 0,9 |
| 10 | 54,4 ms | 7,3 ms | 8,4 ms | 6,5 |
| 100 | 543 ms | 60,8 ms | 10,2 ms | 53 |
| 1000 | 5,42 s | 470 ms | 88,7 ms | 61 |
| 10 000 | 54,2 s | 4,56 s | 1,27 s | 43 |

  - Con 1 punto, la GPU es más lenta que la versión secuencial. Hasta 10 puntos gana OpenMP.
  - De 1000 a 10 000 puntos el kernel tarda 15 veces más para 10 veces más trabajo. Sin comprobar la causa.
- **Inicialización.** Entre 0,21 y 0,25 s, más que el cálculo entero. Incluyéndola, el speedup con bloques de 32 baja a 3,8 (pequeño), 20 (mediano) y 16 (grande), y en el caso pequeño gana OpenMP.
- **Amdahl.** En el caso grande, la derivación (0,160 s, en la CPU) ya tarda más que todo el paso 3 en la GPU. Contándola, el speedup baja de 42 a 19.

---

## Decisión 23. Qué se hace después de B2 (fase B2-opt)

**Opciones.**
- **A. B2-opt y después B3.** Aprovecha que el efecto del bloque está sin explicar, y B3 se mide ya con el kernel mejorado.
- **B. B3 y luego B2-opt si queda tiempo.** Asegura antes un apartado que vale el 20 %, pero habría que repetir sus medidas.
- **C. B3 y terminar sin la parte opcional.**

**Recomendada:** A. **Elegida: A.**

**Ocupación del kernel base** (`--ptxas-options=-v`): 44 registros por hilo, sin memoria compartida ni registros volcados a memoria (*spill*).
- Cada multiprocesador de la RTX 2080 Ti tiene 256 KB de registros y admite 1024 hilos activos: hasta 64 registros de 4 bytes por hilo. Con 44 caben los 1024, así que la ocupación es la máxima con los bloques medidos (potencias de 2 entre 32 y 1024).
- Por tanto, reducir registros no aumentaría los hilos activos, y la ocupación no explica las diferencias entre tamaños de bloque.

**Optimizaciones candidatas, en orden.**
1. Hilos vecinos con la misma derivada (opción B de la decisión 20). Es la opción `-k 1`; `-k 0` conserva el orden original para poder comparar. Barrido `gpu_vecinos`.
2. Exponentes de 1 byte en vez de 4, en las tres versiones.
3. Coordenadas traspuestas en la GPU. Solo tiene sentido con la 1.
4. Guardar solo los exponentes distintos de 0. Cambia la decisión 4 y obliga a repetir las medidas de la CPU.

---

## Decisión 24. Exponentes de 1 byte (fase B2-opt)

**Contexto.** Tras la primera optimización, copiar los datos a la GPU es el 53 % del total en el caso grande. Casi todo son exponentes, guardados como `int` de 4 bytes.

**Opciones.**
- **A. 1 byte en las tres versiones.** El gradiente ocuparía unas 4 veces menos y la comparación seguiría siendo justa. Limita el exponente a 255 y obliga a repetir los barridos de OpenMP.
- **B. 1 byte solo en la GPU.** Las medidas de la CPU siguen valiendo, pero hay que convertir los exponentes antes de copiarlos, y ese tiempo cuenta.
- **C. Dejarlo así y pasar a B3.** La parte opcional ya tiene una optimización analizada, pero la copia queda sin optimizar.

**Recomendada:** A. **Elegida: C.**

**Consecuencia.** La copia CPU→GPU queda como cuello de botella conocido del caso grande, y los exponentes de 1 byte como mejora futura para las conclusiones. Tampoco se hacen las candidatas 3 y 4 de la decisión 23.

---

## Resultados de B2-opt

### Optimización 1: hilos vecinos con la misma derivada

Validada con `-r`: 0 valores distintos. Medianas de 5 repeticiones, en `resultados/gpu_vecinos.csv`.

**Tiempo del kernel (ms), antes → después:**

| Tamaño | Bloque 32 | 64 | 128 | 256 | 512 | 1024 |
|---|---|---|---|---|---|---|
| Pequeño | 6,5 → 1,9 | 7,0 → 1,9 | 7,2 → 1,9 | 6,7 → 1,9 | 5,6 → 2,1 | 6,1 → 2,1 |
| Mediano | 61,1 → 20,1 | 82,1 → 13,1 | 85,5 → 13,0 | 76,7 → 13,2 | 69,6 → 13,6 | 70,8 → 14,6 |
| Grande | 95,0 → 27,1 | 421 → 19,7 | 446 → 19,9 | 303 → 21,0 | 376 → 22,0 | 316 → 22,6 |

- **Mejora del kernel,** comparando el mejor bloque de cada versión: 3,0 veces (pequeño), 4,7 (mediano) y 4,8 (grande).
- **Total con bloques de 64:** 3,4 ms, 18,3 ms y 46,6 ms. Speedup de 261, 295 y 111 frente a la versión secuencial.
- **Por qué mejora.** Los hilos de un mismo grupo de 32 leen los mismos exponentes y coeficientes, y además no divergen. El experimento no separa los dos efectos.
- **El tamaño de bloque casi deja de importar** entre 64 y 1024 (menos de un 16 %). Eso es coherente con que el problema del kernel base fueran los accesos dispersos al gradiente.
- **Con 10 000 puntos** (bloque de 256) el kernel baja de 1260 ms a 94 ms, y ya no crece más que el trabajo: 7 veces más tiempo que con 1000 puntos.
- **Nuevo cuello de botella.** En el caso grande, copiar los datos a la GPU (24,5 ms) ya es el 53 % del total.
- **Valores por defecto nuevos:** `-k 1` y bloques de 64. Los barridos `gpu_bloques` y `gpu_puntos` fijan `-k 0`, para seguir midiendo el kernel base.

---

## Decisión 25. Cómo se reparten las K funciones de un sistema (fase B3)

**Opciones.**
- **A. Todas las derivadas juntas.** `d` recorre las K·N derivadas del Jacobiano, con `k = d / N` y `j = d % N`.
  - A favor: el mismo código para gradiente y Jacobiano, una sola región paralela, un solo lanzamiento de kernel y una sola copia de datos. Reparte bien aunque las funciones tengan distinto número de monomios.
  - En contra: el bucle de las funciones no se ve en el código.
- **B. Una función cada vez.** Se ve claramente que es un sistema, y en la GPU se podría copiar cada función por separado si el sistema no cupiera. Pero son K regiones paralelas y K lanzamientos, con una espera al final de cada uno.
- **C. Un nivel explícito para las funciones** (`collapse(3)`; `p`, `k` y `j` en CUDA). El mismo reparto que A con más código.

**Recomendada:** A. **Elegida: A.** Los comentarios de `fichero_omp.cpp` y del kernel indican dónde está cada función.

---

## Decisión 26. Qué se mide en los sistemas (fase B3)

**Opciones.** Con N = 300 y M = 3000 por función, en secuencial, OpenMP con 12 hilos (un nivel y `collapse`) y GPU:
- **A. Mismo trabajo total:** K = 1, 2, 4 y 8 con P = 1000, 500, 250 y 125. Mide solo lo que cuesta tener más funciones.
- **B. Sistema creciente:** K = 1, 2, 4, 8 y 16 con P = 250. Es el caso real, pero mezcla más trabajo con más memoria (de 14 a 220 MB de gradiente).
- **C. Los dos.**

**Recomendada:** C. **Elegida: C.** Barridos `sistemas_trabajo` y `sistemas_crecientes`.

---

## Resultados de B3 (sistemas de ecuaciones en luna)

Validado con `-r`: 0 valores distintos en OpenMP (un nivel, `collapse` y anidado 3×4) y en la GPU, con el sistema del enunciado y con K = 8. Medianas de 5 repeticiones, N = 300 y M = 3000 por función.

**Mismo trabajo total** (`sistemas_trabajo`), tiempo del paso 3 en ms y speedup:

| K | P | Secuencial | OpenMP, 12 hilos | OpenMP `collapse` | GPU | Copia a la GPU | Kernel |
|---|---|---|---|---|---|---|---|
| 1 | 1000 | 5424 | 470 (11,5) | 470 (11,5) | 18,4 (294) | 2,8 | 13,1 |
| 2 | 500 | 5487 | 480 (11,4) | 483 (11,4) | 20,9 (262) | 5,0 | 13,2 |
| 4 | 250 | 5491 | 486 (11,3) | 505 (10,9) | 25,7 (213) | 9,0 | 13,5 |
| 8 | 125 | 5491 | 504 (10,9) | 517 (10,6) | 35,6 (154) | 17,7 | 14,6 |

**Sistema creciente** (`sistemas_crecientes`), P = 250:

| K | Secuencial | OpenMP, 12 hilos | OpenMP `collapse` | GPU | Copia a la GPU | Kernel |
|---|---|---|---|---|---|---|
| 1 | 1356 | 115 (11,8) | 116 (11,7) | 9,0 (152) | 2,6 | 5,0 |
| 2 | 2742 | 249 (11,0) | 256 (10,7) | 14,7 (187) | 4,9 | 7,6 |
| 4 | 5488 | 485 (11,3) | 506 (10,9) | 25,9 (212) | 9,0 | 13,6 |
| 8 | 10982 | 949 (11,6) | 1002 (11,0) | 49,1 (224) | 17,8 | 25,8 |
| 16 | 22054 | 1929 (11,4) | 1996 (11,0) | 92,4 (239) | 35,3 | 49,2 |

- **Repartir el mismo trabajo en más funciones casi no cuesta al calcular:** de K = 1 a K = 8, el secuencial sube un 1 %, OpenMP un 7 % y el kernel un 11 %.
- **En la GPU lo que crece es la copia.** El gradiente ocupa K veces más y se copia entero aunque haya menos puntos: de 2,8 a 17,7 ms, la mitad del total con K = 8. Por eso el speedup baja de 294 a 154.
- **Con P fijo, el speedup de la GPU sube con K** (de 152 a 239): con 16 veces más trabajo, la GPU solo tarda 10 veces más.
- **OpenMP se mantiene entre 10,9 y 11,8.** Desde K = 2, `collapse` es entre un 1 % y un 6 % más lento que repartir puntos (causa no medida): con 125 puntos o más, los 12 hilos ya tienen trabajo de sobra.
- **Los pasos 1 y 2 pasan a dominar.** Son secuenciales en las tres versiones y crecen con K: 0,23 s con K = 16, 2,5 veces lo que tarda la GPU en el paso 3. Contándolos, el speedup de la GPU baja de 239 a unos 69, y el de OpenMP de 11,4 a 10,3. Es la ley de Amdahl.

---

## Resultados de `float` frente a `double` (decisión 5)

Validado en `double` con `-r`: 0 valores distintos en OpenMP y en la GPU. Medianas de 5 repeticiones, en ms (`float` → `double`):

| Tamaño | Secuencial | OpenMP, 12 hilos | GPU, total | Kernel | Copia a la GPU | Copia de vuelta |
|---|---|---|---|---|---|---|
| Pequeño | 901 → 898 | 76,1 → 76,0 | 3,45 → 3,95 | 1,89 → 1,86 | 0,50 → 0,62 | 0,47 → 0,93 |
| Mediano | 5417 → 5425 | 470 → 470 | 18,5 → 19,4 | 13,1 → 12,2 | 2,8 → 3,0 | 1,4 → 2,7 |
| Grande | 5189 → 5164 | 489 → 489 | 46,6 → 46,1 | 19,6 → 18,6 | 24,6 → 24,7 | 0,5 → 0,9 |

- **El tipo casi no influye.** En la CPU las diferencias son menores del 1 %. En la GPU el kernel no empeora, aunque la tarjeta calcule en `double` unas 32 veces más lento.
- **Por qué.** Para evaluar un monomio se leen sus N exponentes (100, 300 o 1000), pero solo se hacen unas 7 multiplicaciones: 4 variables de exponente medio 2, menos el grado que quita la derivada. El tiempo se va en leer y recorrer exponentes, que son `int` con los dos tipos.
- **Lo que sí cambia es la copia de vuelta,** que dura el doble porque el resultado ocupa el doble. La de ida apenas varía: casi todo son exponentes.
- El kernel sale incluso entre un 1 % y un 7 % más rápido en `double` (causa no medida).
- **Consecuencia.** Con estos datos, `double` daría más precisión casi gratis. Se mantiene `float` porque todos los barridos están hechos con él. Con monomios densos (muchas variables por monomio) habría que volver a medir.

---

## Tamaños de referencia (fase A4)

**Calibración en luna** (secuencial, s = 4, una ejecución; `resultados/calibracion.csv`):

| Caso | Gradiente | Paso 3 por punto | Por iteración (monomio × variable) | Derivación |
|---|---|---|---|---|
| N=100, M=10³ | 1,6 MB | 0,93 ms | 2,3 ns | 0,003 s |
| N=300, M=3·10³ | 14 MB | 5,4 ms | 1,5 ns | 0,017 s |
| N=1000, M=10⁴ | 160 MB | 51,6 ms | 1,3 ns | 0,45 s |

Coste del paso 3: unas P·s·M·N iteraciones del bucle interior.

**Tamaños elegidos** (barrido `referencia` de `example_run.sh`):

| Tamaño | Caso | Tiempo esperado | Gradiente |
|---|---|---|---|
| Pequeño | N=100, M=10³, P=1000 | ~0,9 s | cabe en caché |
| Mediano | N=300, M=3·10³, P=1000 | ~5,4 s | en el límite de la L3 de un socket (15 MB) |
| Grande | N=1000, M=10⁴, P=100 | ~5,2 s | 160 MB, no cabe |

**Observaciones.**
- En un solo hilo, el caso grande no va más lento por iteración: lee unos 3 GB/s, por debajo del ancho de banda de memoria. Con 12 hilos podría dejar de ser así; está por ver en B1.
- Con un hilo por punto, P = 100 da muy pocos hilos a la GPU. Puede que en B2 haya que barrer P o repartir por pares punto-derivada.

---

## Detalles menores de A3

- **Resultado.** `resultado[P·K·N]`, con un punto por fila: `resultado[p*K*N + k*N + j]` = ∂fₖ/∂xⱼ en el punto p. `ejecucion_CPU()` lo reserva y lo devuelve, como sugería la plantilla, y `main` lo libera.
- **Modos.**
  - El modo se comprueba antes de leer el fichero.
  - Los modos 1 y 2 avisan de que están pendientes hasta la parte B.
- **Tiempos.** `Time` pasa a llamarse `Tiempo de evaluacion (paso 3)` y mide solo el paso 3.
- **Impresión del paso 3 (con `-d`).** Una línea por punto y función: `∇f(1, 2, 3) = (8, 15, 8)`. Los resultados se imprimen sumando 0.0, para que un −0 (por ejemplo, −1·0) salga como `0`.
- **Caso nuevo `casos/evaluacion.txt`.** Exponentes mayores que 1, constantes, una variable ausente, coordenadas nulas, negativas y decimales, y tres puntos. Los resultados esperados están calculados a mano en los comentarios.

---

## Detalles menores de A1 (sin alternativas que cambien el diseño)

- **Opciones nuevas de `main.cpp`.**
  - `-f FICHERO`: fichero de entrada.
  - `-d`: imprime las funciones y los puntos leídos. Usa la variable `data_print` de la plantilla.
- **Valores por defecto** (en `definitions.h`): modo 0 (secuencial), 1 hilo y bloques de 256 hilos (de 64 desde B2-opt).
- **Nombres en la impresión.**
  - Variables: `x`, `y`, `z` con hasta 3 variables, como en el enunciado; `x1 ... xN` con más.
  - Funciones: `f` si hay una sola; `f1 ... fK` si hay varias.
  - Notación: `3*x*y + x^2*z - 7`.
- **Errores.** Un error de lectura o de memoria termina el programa con un mensaje en `stderr`. Las reservas se comprueban todas en `reservar_memoria()`.
- **Fallos de la plantilla corregidos en `main.cpp`.**
  - `mode` empezaba en 1.
  - `-h` no se reconocía.
  - `th` y `blockSize` no estaban inicializados.
  - Los `printf` usaban `%d` con `unsigned long`.
  - El índice sin signo se comparaba con `argc`.
  - `strcpy` a un búfer de 100 caracteres se desbordaba con argumentos largos.
  - Una opción sin valor al final de la línea leía `argv[argc]`, que es NULL.
  - Se quitan `-o`, `-s` y las variables sin uso, que venían de la plantilla de CSV.
- **`fichero_common.h`**: se quitan las declaraciones de funciones que no existían.

---

## Pendientes

- [x] Recompilar con `type_data` = `double` y repetir las mediciones, para comparar con `float` (decisión 5). Barrido `precision`, que compila con `EXTRA_CCFLAGS=-DDATOS_DOUBLE`.
- [x] Repaso final: validar en luna el límite de los exponentes (se rechazan los mayores que `INT_MAX`, que antes se convertían en otro número sin avisar).
- [x] Aplicar en el Makefile `-O2` (decisión 1) y `-Wall` en lugar de `-w`.
- [x] Validar en luna que la plantilla compila y se ejecuta (fase A0).
- [x] Validar en luna que un kernel mínimo compilado con nvcc 12.6 corre con el driver 535 (fase A0).
- [x] A1: validar en luna la lectura e impresión de `casos/enunciado.txt` y `casos/prueba_lectura.txt`, y los mensajes de error.
- [x] A1: confirmar que `make` no da avisos en `main.cpp` ni en `fichero_common.cpp`. Hecho: "sin avisos".
- [x] A2: validar en luna los pasos 1 y 2 con `casos/enunciado.txt`, `casos/prueba_lectura.txt` y una función constante.
- [x] A3: en `main.cpp`, comprobar el modo antes de leer el fichero.
- [x] A3: validar en luna el paso 3 con `casos/enunciado.txt`, `casos/prueba_lectura.txt` y `casos/evaluacion.txt`.
- [x] A4: validar el generador (`-g` con `-d`) y el CSV; hacer la calibración y elegir los tamaños pequeño, mediano y grande.
- [x] Derivación con acceso por filas (decisión 14).
- [x] A4: medición secuencial de referencia (5 repeticiones, mediana) en los tres tamaños. Medianas: 0,874 s, 5,408 s y 5,160 s, con una dispersión menor del 0,3 %.
- [x] A5: validar el sistema del enunciado, la agrupación de términos, la nueva derivación (salida igual que antes y tiempo menor) y el barrido `referencia_sistemas`.
  - La derivación del caso grande baja de 0,45 s a 0,163 s, y la salida es idéntica a la anterior.
  - Jacobiano con K = 4, N = 300, M = 3000 y P = 250: mediana de 5,496 s, frente a 5,408 s con K = 1 y P = 1000 (el mismo trabajo).
- [x] Cerrar la Parte A (lo decide el alumno) antes de empezar B1.
- [x] B1: validar en luna las tres versiones OpenMP con `-r`: 0 valores distintos en todas.
- [x] B1: repetir los cuatro barridos con el código alineado y analizar los resultados.
- [x] B1: explicar por qué el anidado tarda cerca de un 50 % más de lo esperado (en parte, la frecuencia de los núcleos).
- [x] B2: validar en luna la versión CUDA con `-r`: 0 valores distintos en todos los casos.
- [x] B2: ejecutar los barridos `gpu_bloques` y `gpu_puntos` y analizar los resultados.
- [x] B2-opt (opcional): hilos vecinos con la misma derivada (opción B de la decisión 20).
- [x] B3: validar y medir el Jacobiano en OpenMP y CUDA.

**Mejoras descartadas al cerrar B2-opt (decisión 24). Sirven como trabajo futuro:**
- [ ] B2-opt (opcional): exponentes de 1 byte.
- [ ] B2-opt (opcional): coordenadas en memoria compartida (opción B de la decisión 21).
- [ ] B2-opt (opcional): trasponer `resultado` y `coord` (una derivada o variable por fila) para que los accesos de un hilo por punto sean coalescentes, y medirlo.
- [ ] B1/B2-opt (opcional): intercambio de bucles o *tiling* del paso 3 para gradientes que no caben en la caché (decisión 10).
- [ ] B2-opt (opcional): probar el gradiente implícito con productos parciales (opción B de la decisión 8) y medirlo contra A.
