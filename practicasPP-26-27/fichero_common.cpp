#include "definitions.h"
#include "fichero_common.h"
#include "wtime.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>

using namespace std;

// Con hasta 3 variables se llaman x, y, z, como en el enunciado; con más, x1, x2, ...
static const char LETRAS_VARIABLES[] = "xyz";
static const TYPE_DATA MAX_VARIABLES_CON_LETRA = sizeof(LETRAS_VARIABLES) - 1;

/* ------------------------------------------------------------------ */
/* Memoria                                                             */
/* ------------------------------------------------------------------ */

// malloc con comprobación: sin memoria el programa no puede seguir, así que
// dice qué estaba reservando y termina. malloc(0) puede devolver NULL sin
// que sea un error (por ejemplo, derivadas de funciones constantes).
void *reservar_memoria(size_t bytes, const char *que)
{
	void *p = malloc(bytes);
	if (p == NULL && bytes > 0) {
		fprintf(stderr, "Error: no hay memoria para %s (%zu bytes)\n", que, bytes);
		exit(EXIT_FAILURE);
	}
	return p;
}

void liberar_polinomios(Polinomios *p)
{
	free(p->inicio);
	free(p->coef);
	free(p->exp);
}

void liberar_puntos(Puntos *p)
{
	free(p->coord);
}

/* ------------------------------------------------------------------ */
/* Lectura de la entrada                                               */
/* ------------------------------------------------------------------ */

// Termina el programa diciendo qué dato del fichero falta o es incorrecto.
static void error_lectura(const char *fichero, const char *formato, ...)
{
	va_list args;
	fprintf(stderr, "Error en el fichero %s: ", fichero);
	va_start(args, formato);
	vfprintf(stderr, formato, args);
	va_end(args);
	fprintf(stderr, "\n");
	exit(EXIT_FAILURE);
}

// Avanza hasta el siguiente dato saltando espacios, saltos de línea y
// comentarios (desde '#' hasta el final de la línea).
static void saltar_comentarios(FILE *fp)
{
	int c;
	while ((c = fgetc(fp)) != EOF) {
		if (c == '#') {
			while ((c = fgetc(fp)) != EOF && c != '\n')
				;
		} else if (!isspace(c)) {
			ungetc(c, fp);
			return;
		}
	}
}

// Leen el siguiente dato del fichero. Devuelven 1 si lo han podido leer.
// Se lee dato a dato con fscanf, sin búfer de línea, así que no hay límite
// de longitud de línea.
static int leer_entero(FILE *fp, long *valor)
{
	saltar_comentarios(fp);
	return fscanf(fp, "%ld", valor) == 1;
}

static int leer_real(FILE *fp, type_data *valor)
{
	double leido;	// se lee como double para que funcione igual con type_data float o double
	saltar_comentarios(fp);
	if (fscanf(fp, "%lf", &leido) != 1)
		return 0;
	*valor = (type_data) leido;
	return 1;
}

// Cabecera: N, K y el número de monomios de cada función.
// inicio[] guarda las sumas acumuladas de esos números: así la función k
// ocupa los monomios inicio[k] .. inicio[k+1]-1 y el total es inicio[K].
static void leer_cabecera(FILE *fp, const char *fichero, Polinomios *f)
{
	long valor;
	TYPE_DATA k;

	if (!leer_entero(fp, &valor) || valor < 1)
		error_lectura(fichero, "se esperaba el número de variables N (entero >= 1)");
	f->num_variables = (TYPE_DATA) valor;
	if (!leer_entero(fp, &valor) || valor < 1)
		error_lectura(fichero, "se esperaba el número de funciones K (entero >= 1)");
	f->num_polinomios = (TYPE_DATA) valor;

	f->inicio = (TYPE_DATA *) reservar_memoria((f->num_polinomios + 1) * sizeof(TYPE_DATA), "el inicio de cada función");
	f->inicio[0] = 0;
	for (k = 0; k < f->num_polinomios; k++) {
		if (!leer_entero(fp, &valor) || valor < 1)
			error_lectura(fichero, "se esperaba el número de monomios de la función %lu (entero >= 1)", k + 1);
		f->inicio[k + 1] = f->inicio[k] + (TYPE_DATA) valor;
	}
	f->num_monomios = f->inicio[f->num_polinomios];
}

// Un monomio por fila: el coeficiente y los N exponentes.
static void leer_monomios(FILE *fp, const char *fichero, Polinomios *f)
{
	TYPE_DATA N = f->num_variables, k, i, j;
	long valor;

	f->coef = (type_data *) reservar_memoria(f->num_monomios * sizeof(type_data), "los coeficientes");
	f->exp = (int *) reservar_memoria(f->num_monomios * N * sizeof(int), "los exponentes");
	for (k = 0; k < f->num_polinomios; k++) {
		for (i = f->inicio[k]; i < f->inicio[k + 1]; i++) {
			TYPE_DATA monomio = i - f->inicio[k] + 1;	// posición dentro de su función, para los mensajes
			if (!leer_real(fp, &f->coef[i]))
				error_lectura(fichero, "se esperaba el coeficiente del monomio %lu de la función %lu", monomio, k + 1);
			for (j = 0; j < N; j++) {
				// los exponentes se guardan como int: uno mayor se convertiría en otro número
				if (!leer_entero(fp, &valor) || valor < 0 || valor > INT_MAX)
					error_lectura(fichero, "se esperaba el exponente %lu del monomio %lu de la función %lu (entero entre 0 y %d)", j + 1, monomio, k + 1, INT_MAX);
				f->exp[i * N + j] = (int) valor;
			}
		}
	}
}

// P y después una fila de N coordenadas por punto.
static void leer_puntos(FILE *fp, const char *fichero, TYPE_DATA num_variables, Puntos *pts)
{
	TYPE_DATA N = num_variables, p, j;
	long valor;

	if (!leer_entero(fp, &valor) || valor < 1)
		error_lectura(fichero, "se esperaba el número de puntos P (entero >= 1)");
	pts->num_puntos = (TYPE_DATA) valor;
	pts->num_variables = N;
	pts->coord = (type_data *) reservar_memoria(pts->num_puntos * N * sizeof(type_data), "las coordenadas de los puntos");
	for (p = 0; p < pts->num_puntos; p++)
		for (j = 0; j < N; j++)
			if (!leer_real(fp, &pts->coord[p * N + j]))
				error_lectura(fichero, "se esperaba la coordenada %lu del punto %lu", j + 1, p + 1);
}

// Copia el monomio origen (coeficiente y fila de exponentes) a la posición destino.
static void copiar_monomio(Polinomios *f, TYPE_DATA origen, TYPE_DATA destino)
{
	TYPE_DATA N = f->num_variables;
	if (origen == destino)
		return;
	f->coef[destino] = f->coef[origen];
	memcpy(&f->exp[destino * N], &f->exp[origen * N], N * sizeof(int));
}

// Agrupa los términos semejantes de cada función (decisión 13): si dos monomios
// de la misma función tienen los mismos exponentes, se suman sus coeficientes
// en el primero y se quita el segundo; después se quitan los que se han
// anulado (por ejemplo, 2x - 2x). Se conserva el orden en que estaban
// escritos. Los arrays se compactan en el sitio, sin reservar memoria nueva.
// Cuesta O(M²·N) por función: se usa solo con ficheros escritos a mano.
// Devuelve cuántos monomios se han quitado.
static TYPE_DATA agrupar_terminos_semejantes(Polinomios *f)
{
	TYPE_DATA N = f->num_variables, K = f->num_polinomios, k, i, a, fin;
	TYPE_DATA w = 0;	// siguiente posición libre en los arrays ya compactados
	TYPE_DATA total_original = f->num_monomios, inicio_k;

	for (k = 0; k < K; k++) {
		inicio_k = w;	// la función k empezará aquí cuando esté compactada
		for (i = f->inicio[k]; i < f->inicio[k + 1]; i++) {
			// ¿hay ya un monomio de esta función con los mismos exponentes?
			for (a = inicio_k; a < w; a++)
				if (memcmp(&f->exp[a * N], &f->exp[i * N], N * sizeof(int)) == 0)
					break;
			if (a < w) {
				f->coef[a] += f->coef[i];
			} else {
				copiar_monomio(f, i, w);
				w++;
			}
		}
		// Quita los monomios que han quedado con coeficiente 0
		fin = w;
		w = inicio_k;
		for (a = inicio_k; a < fin; a++)
			if (f->coef[a] != 0) {
				copiar_monomio(f, a, w);
				w++;
			}
		// inicio[k] ya no hace falta (se usó al empezar esta función), así que
		// se puede sobrescribir con el inicio nuevo
		f->inicio[k] = inicio_k;
	}
	f->inicio[K] = w;
	f->num_monomios = w;
	return total_original - w;
}

// Lee el fichero de entrada completo. El formato está descrito en
// DECISIONES.md (decisión 3) y con un ejemplo en casos/enunciado.txt.
void leer_entrada(const char *fichero, Polinomios *funciones, Puntos *puntos)
{
	FILE *fp = fopen(fichero, "r");
	if (fp == NULL)
		error_lectura(fichero, "no se puede abrir (%s)", strerror(errno));

	TYPE_DATA agrupados;

	leer_cabecera(fp, fichero, funciones);
	leer_monomios(fp, fichero, funciones);
	agrupados = agrupar_terminos_semejantes(funciones);
	if (agrupados > 0)
		printf("Aviso: se han agrupado o anulado %lu terminos semejantes de la entrada\n", agrupados);
	leer_puntos(fp, fichero, funciones->num_variables, puntos);

	// Si sobran datos, algún recuento (de monomios o de puntos) no cuadra con lo escrito
	saltar_comentarios(fp);
	if (fgetc(fp) != EOF)
		error_lectura(fichero, "sobran datos al final: revisa el número de monomios de cada función y el de puntos");
	fclose(fp);
}

/* ------------------------------------------------------------------ */
/* Generador de casos aleatorios (opción -g, decisión 11)              */
/* ------------------------------------------------------------------ */

// Lee "N,K,M,P,s,semilla" del argumento de -g.
void leer_parametros_generador(const char *texto, ParametrosGenerador *gen)
{
	long n, k, m, p, s, semilla;
	char sobra;

	// %c solo se rellena si hay algo detrás del último número: así se detecta
	if (sscanf(texto, "%ld,%ld,%ld,%ld,%ld,%ld%c", &n, &k, &m, &p, &s, &semilla, &sobra) != 6
	    || n < 1 || k < 1 || m < 1 || p < 1 || s < 1 || s > n || semilla < 0) {
		fprintf(stderr, "Error en -g %s: se esperaba N,K,M,P,s,semilla con todos >= 1 (semilla >= 0) y s <= N\n", texto);
		exit(EXIT_FAILURE);
	}
	gen->num_variables = (TYPE_DATA) n;
	gen->num_funciones = (TYPE_DATA) k;
	gen->monomios_por_funcion = (TYPE_DATA) m;
	gen->num_puntos = (TYPE_DATA) p;
	gen->vars_por_monomio = (TYPE_DATA) s;
	gen->semilla = (unsigned int) semilla;
}

// Número real uniforme en [-max, max]
static type_data aleatorio_simetrico(double max)
{
	return (type_data) (max * (2.0 * rand() / RAND_MAX - 1.0));
}

// Genera K funciones de M monomios en N variables y P puntos aleatorios. Cada
// monomio tiene exactamente s variables distintas, con exponentes entre 1 y
// EXPONENTE_MAXIMO_GENERADO. Con la misma semilla sale siempre el mismo caso.
void generar_entrada(const ParametrosGenerador *gen, Polinomios *f, Puntos *pts)
{
	TYPE_DATA N = gen->num_variables, K = gen->num_funciones, M = gen->monomios_por_funcion;
	TYPE_DATA i, k, v, otra, aux;
	TYPE_DATA *variables;	// permutación de 0..N-1 de la que se toman las s variables de cada monomio

	srand(gen->semilla);
	f->num_variables = N;
	f->num_polinomios = K;
	f->num_monomios = K * M;
	f->inicio = (TYPE_DATA *) reservar_memoria((K + 1) * sizeof(TYPE_DATA), "el inicio de cada función");
	for (k = 0; k <= K; k++)
		f->inicio[k] = k * M;
	f->coef = (type_data *) reservar_memoria(K * M * sizeof(type_data), "los coeficientes");
	f->exp = (int *) reservar_memoria(K * M * N * sizeof(int), "los exponentes");
	memset(f->exp, 0, K * M * N * sizeof(int));

	variables = (TYPE_DATA *) reservar_memoria(N * sizeof(TYPE_DATA), "la permutación de variables");
	for (v = 0; v < N; v++)
		variables[v] = v;
	for (i = 0; i < K * M; i++) {
		f->coef[i] = aleatorio_simetrico(VALOR_MAXIMO_GENERADO);
		// Fisher-Yates parcial: cada paso lleva a la posición v una variable al
		// azar de las que quedan detrás, así que las s primeras son distintas
		for (v = 0; v < gen->vars_por_monomio; v++) {
			otra = v + (TYPE_DATA) rand() % (N - v);
			aux = variables[v];
			variables[v] = variables[otra];
			variables[otra] = aux;
			f->exp[i * N + variables[v]] = 1 + rand() % EXPONENTE_MAXIMO_GENERADO;
		}
	}
	free(variables);

	pts->num_puntos = gen->num_puntos;
	pts->num_variables = N;
	pts->coord = (type_data *) reservar_memoria(pts->num_puntos * N * sizeof(type_data), "las coordenadas de los puntos");
	for (i = 0; i < pts->num_puntos * N; i++)
		pts->coord[i] = aleatorio_simetrico(VALOR_MAXIMO_GENERADO);
}

/* ------------------------------------------------------------------ */
/* Derivación simbólica: PASO 1 y PASO 2                               */
/* ------------------------------------------------------------------ */

// Deriva cada función f_k respecto a cada variable x_j y guarda el resultado
// en g (decisión 8): g tiene K·N polinomios y ∂f_k/∂x_j es el polinomio k*N + j.
// Así la fila k del Jacobiano son los polinomios k*N .. k*N + N-1; con K = 1,
// g es el gradiente.
// Regla del PASO 1 para cada monomio:
//     ∂/∂x_j (c · x^a) = (c·a_j) · x^(a - e_j)   si a_j > 0,   0 si a_j = 0
// donde x^(a - e_j) son los mismos exponentes con el de x_j un grado menos.
// Las dos pasadas recorren f->exp por filas (cada monomio y, dentro, sus N
// variables), que es como está en memoria: así se aprovecha la caché.
void derivar(const Polinomios *f, Polinomios *g)
{
	TYPE_DATA N = f->num_variables, K = f->num_polinomios, D = K * N, k, j, i, d, r;
	TYPE_DATA *siguiente;	// [D]: siguiente posición libre de cada derivada

	g->num_variables = N;
	g->num_polinomios = D;
	g->inicio = (TYPE_DATA *) reservar_memoria((D + 1) * sizeof(TYPE_DATA), "el inicio de cada derivada");

	// Primera pasada: la derivada (k, j) tiene tantos monomios como monomios de
	// f_k contienen x_j (los demás dan 0). Cada recuento se acumula en
	// inicio[d + 1], y con las sumas acumuladas sale inicio[], igual que al leer
	// la entrada.
	memset(g->inicio, 0, (D + 1) * sizeof(TYPE_DATA));
	for (k = 0; k < K; k++)
		for (i = f->inicio[k]; i < f->inicio[k + 1]; i++)
			for (j = 0; j < N; j++)
				if (f->exp[i * N + j] > 0)
					g->inicio[k * N + j + 1]++;
	for (d = 0; d < D; d++)
		g->inicio[d + 1] += g->inicio[d];
	g->num_monomios = g->inicio[D];

	// Segunda pasada: aplica la regla a cada monomio y cada variable que
	// contiene. siguiente[d] dice dónde va el próximo monomio de la derivada d;
	// como los monomios de f se recorren en orden, los derivados conservan el
	// orden que tenían en f.
	g->coef = (type_data *) reservar_memoria(g->num_monomios * sizeof(type_data), "los coeficientes de las derivadas");
	g->exp = (int *) reservar_memoria(g->num_monomios * N * sizeof(int), "los exponentes de las derivadas");
	siguiente = (TYPE_DATA *) reservar_memoria(D * sizeof(TYPE_DATA), "las posiciones libres de cada derivada");
	memcpy(siguiente, g->inicio, D * sizeof(TYPE_DATA));
	for (k = 0; k < K; k++)
		for (i = f->inicio[k]; i < f->inicio[k + 1]; i++)
			for (j = 0; j < N; j++)
				if (f->exp[i * N + j] > 0) {
					r = siguiente[k * N + j]++;
					g->coef[r] = f->coef[i] * f->exp[i * N + j];
					memcpy(&g->exp[r * N], &f->exp[i * N], N * sizeof(int));
					g->exp[r * N + j]--;	// x_j pierde un grado
				}
	free(siguiente);
}

// Bytes que ocupa un conjunto de polinomios. Sirve para ver cuánto cuesta
// guardar el gradiente de forma explícita.
size_t bytes_polinomios(const Polinomios *p)
{
	return (p->num_polinomios + 1) * sizeof(TYPE_DATA)
	       + p->num_monomios * (sizeof(type_data) + p->num_variables * sizeof(int));
}

/* ------------------------------------------------------------------ */
/* Impresión legible                                                   */
/* ------------------------------------------------------------------ */

static void imprimir_variable(TYPE_DATA j, TYPE_DATA num_variables)
{
	if (num_variables <= MAX_VARIABLES_CON_LETRA)
		printf("%c", LETRAS_VARIABLES[j]);
	else
		printf("x%lu", j + 1);
}

// Con una sola función se llama f, como en el enunciado; con varias, f1, f2, ...
static void imprimir_nombre_funcion(TYPE_DATA k, TYPE_DATA num_funciones)
{
	if (num_funciones == 1)
		printf("f");
	else
		printf("f%lu", k + 1);
}

// Escribe el monomio i en la misma notación que se usaría a mano: 3*x*y, x^2*z, 5.
// El signo hace de separador (" + " o " - "), salvo en el primer monomio.
static void imprimir_monomio(const Polinomios *p, TYPE_DATA i, int es_primero)
{
	TYPE_DATA N = p->num_variables, j;
	const int *e = &p->exp[i * N];
	double valor = fabs((double) p->coef[i]);
	int hay_variables = 0, hay_algo_escrito = 0;

	for (j = 0; j < N; j++)
		if (e[j] > 0)
			hay_variables = 1;

	if (es_primero) {
		if (p->coef[i] < 0)
			printf("-");
	} else {
		printf("%s", p->coef[i] < 0 ? " - " : " + ");
	}
	// El coeficiente 1 no se escribe delante de variables: x*y en lugar de 1*x*y
	if (valor != 1.0 || !hay_variables) {
		printf("%g", valor);
		hay_algo_escrito = 1;
	}
	for (j = 0; j < N; j++) {
		if (e[j] == 0)
			continue;
		if (hay_algo_escrito)
			printf("*");
		imprimir_variable(j, N);
		if (e[j] > 1)
			printf("^%d", e[j]);
		hay_algo_escrito = 1;
	}
}

// Escribe el polinomio k del conjunto, sin nombre ni salto de línea.
void imprimir_polinomio(const Polinomios *p, TYPE_DATA k)
{
	TYPE_DATA i;
	if (p->inicio[k] == p->inicio[k + 1]) {	// sin monomios: una derivada nula
		printf("0");
		return;
	}
	for (i = p->inicio[k]; i < p->inicio[k + 1]; i++)
		imprimir_monomio(p, i, i == p->inicio[k]);
}

static void imprimir_nombre_derivada(TYPE_DATA k, TYPE_DATA j, TYPE_DATA num_funciones, TYPE_DATA num_variables)
{
	printf("∂");
	imprimir_nombre_funcion(k, num_funciones);
	printf("/∂");
	imprimir_variable(j, num_variables);
}

// PASO 1, como en el enunciado:
//     ∂f/∂x = ∂/∂x(3*x*y + 4*y*z + 2*x + 5) = 3*y + 0 + 2 + 0 = 3*y + 2
// Primero la derivada de cada monomio de f por separado y después la derivada
// simplificada. Las dos salen de g, sin volver a derivar: como los monomios
// derivados conservan el orden de f, cada monomio de f que contiene x_j se
// corresponde con el siguiente monomio de la derivada (k, j).
void imprimir_paso1(const Polinomios *f, const Polinomios *g)
{
	TYPE_DATA N = f->num_variables, K = f->num_polinomios, k, j, i, r;

	printf("PASO 1. Derivadas parciales\n");
	for (k = 0; k < K; k++)
		for (j = 0; j < N; j++) {
			imprimir_nombre_derivada(k, j, K, N);
			printf(" = ∂/∂");
			imprimir_variable(j, N);
			printf("(");
			imprimir_polinomio(f, k);
			printf(") = ");
			r = g->inicio[k * N + j];
			for (i = f->inicio[k]; i < f->inicio[k + 1]; i++) {
				int es_primero = (i == f->inicio[k]);
				if (f->exp[i * N + j] > 0)
					imprimir_monomio(g, r++, es_primero);
				else
					printf("%s", es_primero ? "0" : " + 0");
			}
			if (f->inicio[k] == f->inicio[k + 1])	// función nula (todo se anuló al agrupar)
				printf("0");
			printf(" = ");
			imprimir_polinomio(g, k * N + j);
			printf("\n");
		}
}

// PASO 2: el gradiente como vector de N polinomios, como en el enunciado:
//     ∇f = (∂f/∂x, ∂f/∂y, ∂f/∂z) = (3*y + 2, 3*x + 4*z, 4*y)
// Con varias funciones, una línea por fila del Jacobiano.
void imprimir_paso2(const Polinomios *f, const Polinomios *g)
{
	TYPE_DATA N = f->num_variables, K = f->num_polinomios, k, j;

	printf("PASO 2. %s\n", K == 1 ? "Gradiente" : "Jacobiano (una fila por función)");
	for (k = 0; k < K; k++) {
		printf("∇");
		imprimir_nombre_funcion(k, K);
		printf(" = (");
		for (j = 0; j < N; j++) {
			if (j > 0)
				printf(", ");
			imprimir_nombre_derivada(k, j, K, N);
		}
		printf(") = (");
		for (j = 0; j < N; j++) {
			if (j > 0)
				printf(", ");
			imprimir_polinomio(g, k * N + j);
		}
		printf(")\n");
	}
}

// PASO 3: el gradiente evaluado en cada punto, como en el enunciado:
//     ∇f(1, 2, 3) = (8, 15, 8)
// Con varias funciones, una línea por función y punto: ∇f1(...), ∇f2(...)
void imprimir_paso3(const Polinomios *f, const Puntos *pts, const type_data *resultado)
{
	TYPE_DATA N = f->num_variables, K = f->num_polinomios, p, k, j;

	printf("PASO 3. Evaluación en %s\n", pts->num_puntos == 1 ? "el punto" : "los puntos");
	for (p = 0; p < pts->num_puntos; p++)
		for (k = 0; k < K; k++) {
			printf("∇");
			imprimir_nombre_funcion(k, K);
			printf("(");
			for (j = 0; j < N; j++)
				printf("%s%g", j == 0 ? "" : ", ", (double) pts->coord[p * N + j]);
			printf(") = (");
			// + 0.0 convierte un -0 (por ejemplo, -1 * 0) en 0 al imprimir
			for (j = 0; j < N; j++)
				printf("%s%g", j == 0 ? "" : ", ", (double) resultado[p * K * N + k * N + j] + 0.0);
			printf(")\n");
		}
}

// Las K funciones de entrada, una por línea: f = 3*x*y + 4*y*z + 2*x + 5
void imprimir_funciones(const Polinomios *f)
{
	TYPE_DATA k;
	for (k = 0; k < f->num_polinomios; k++) {
		imprimir_nombre_funcion(k, f->num_polinomios);
		printf(" = ");
		imprimir_polinomio(f, k);
		printf("\n");
	}
}

void imprimir_puntos(const Puntos *pts)
{
	TYPE_DATA N = pts->num_variables, p, j;
	for (p = 0; p < pts->num_puntos; p++) {
		printf("Punto %lu: (", p + 1);
		for (j = 0; j < N; j++)
			printf("%s%g", j == 0 ? "" : ", ", (double) pts->coord[p * N + j]);
		printf(")\n");
	}
}

/* ------------------------------------------------------------------ */
/* Validación                                                          */
/* ------------------------------------------------------------------ */

// Compara un resultado paralelo con el secuencial. Devuelve 1 si todos los
// valores están dentro de la tolerancia y 0 si no.
// El error es |a - b| / max(|a|, 1): relativo en los valores grandes y absoluto
// en los pequeños, porque dividir por un valor casi nulo dispararía el error.
int comparar_resultados(const type_data *referencia, const type_data *resultado, TYPE_DATA total)
{
	TYPE_DATA i, distintos = 0, fuera = 0;
	double error, error_maximo = 0;

	for (i = 0; i < total; i++) {
		if (resultado[i] == referencia[i])
			continue;
		distintos++;
		error = fabs((double) resultado[i] - referencia[i]) / fmax(fabs((double) referencia[i]), 1.0);
		if (!(error <= TOLERANCIA))	// escrito así, un NaN también cuenta como fallo
			fuera++;
		if (error > error_maximo)
			error_maximo = error;
	}
	printf("\nCOMPARACION CON LA VERSION SECUENCIAL: %s\n", fuera == 0 ? "CORRECTO" : "ERROR");
	printf("%lu valores, %lu distintos, %lu fuera de tolerancia (%g), error maximo %g\n",
	       total, distintos, fuera, TOLERANCIA, error_maximo);
	return fuera == 0;
}
