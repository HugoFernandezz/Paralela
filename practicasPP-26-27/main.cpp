#include "definitions.h"
#include "wtime.h"
#include "fichero_common.h"
#include "fichero_cpu.h"
#include "fichero_omp.h"
#include "fichero_gpu.h"
#include <errno.h>


using namespace std;

static void mostrar_uso(const char *programa)
{
	printf("Uso: %s (-f FICHERO | -g N,K,M,P,s,SEMILLA) [-m MODO] [-t HILOS|EXTxINT] [-u] [-b BLOQUE] [-k VECINOS] [-c CSV] [-r] [-d] [-v] [-h]\n", programa);
	printf("\t<Params>\n");
	printf("\t\t-f FICHERO\tfichero de entrada con las funciones y los puntos\n");
	printf("\t\t-g N,K,M,P,s,SEMILLA\tgenera K funciones de M monomios en N variables\n");
	printf("\t\t\t\t(s variables por monomio) y P puntos aleatorios\n");
	printf("\t\t-c CSV\t\tañade una fila con los tiempos al fichero CSV\n");
	printf("\t\t-m MODO\t\t0 secuencial (por defecto), 1 OpenMP, 2 GPU\n");
	printf("\t\t-t HILOS\thilos de OpenMP (por defecto %d), repartidos por puntos\n", HILOS_POR_DEFECTO);
	printf("\t\t-t EXTxINT\tOpenMP anidado: EXT hilos para los puntos e INT por punto para las derivadas\n");
	printf("\t\t-u\t\tOpenMP con collapse: une los bucles de puntos y derivadas\n");
	printf("\t\t-r\t\tcompara el resultado con el de la version secuencial\n");
	printf("\t\t-b BLOQUE\thilos por bloque en la GPU (por defecto %d)\n", TAM_BLOQUE_POR_DEFECTO);
	printf("\t\t-k VECINOS\tque comparten los hilos vecinos en la GPU: 0 el punto, 1 la derivada (por defecto %d)\n", VECINOS_POR_DEFECTO);
	printf("\t\t-d\t\tmuestra las funciones y los puntos leídos\n");
	printf("\t\t-v\t\tOutput version information and exit\n");
	printf("\t\t-h\t\tmuestra esta ayuda y termina\n");
}

// Lee el valor de -t: "12" (un nivel) o "3x4" (anidado). Con un nivel deja
// *th_interno a 0. Devuelve 0 si el texto no es válido.
static int leer_hilos(const char *texto, TYPE_DATA *th, TYPE_DATA *th_interno)
{
	long externo, interno;
	char sobra;

	// %c solo se rellena si sobra texto detrás del último número
	if (sscanf(texto, "%ldx%ld%c", &externo, &interno, &sobra) == 2 && externo >= 1 && interno >= 1) {
		*th = (TYPE_DATA) externo;
		*th_interno = (TYPE_DATA) interno;
		return 1;
	}
	if (sscanf(texto, "%ld%c", &externo, &sobra) == 1 && externo >= 1) {
		*th = (TYPE_DATA) externo;
		*th_interno = 0;
		return 1;
	}
	return 0;
}

// Escribe ",valor" con el valor de una variable de entorno de OpenMP. Las comas
// del valor ("dynamic,1") pasan a ':' para no partir la columna del CSV.
static void escribir_variable_omp(FILE *fp, const char *nombre)
{
	const char *v = getenv(nombre);

	fputc(',', fp);
	if (v == NULL)
		v = "defecto";
	for (; *v != '\0'; v++)
		fputc(*v == ',' ? ':' : *v, fp);
}

// Añade una fila al CSV de resultados (decisión 12). Si el fichero está vacío
// o no existe, escribe antes la cabecera. gen es NULL si la entrada es un fichero.
// tgpu y t_inicializacion solo se usan en el modo GPU.
static void escribir_fila_csv(const char *csv, const char *fichero, const ParametrosGenerador *gen,
                              TYPE_DATA mode, TYPE_DATA th, TYPE_DATA blockSize,
                              const Polinomios *f, const Polinomios *g, const Puntos *pts,
                              double t_entrada, double t_derivacion, double t_paso3, const char *variante,
                              const TiemposGPU *tgpu, double t_inicializacion)
{
	FILE *fp = fopen(csv, "a");
	if (fp == NULL) {
		fprintf(stderr, "Error: no se puede abrir el CSV %s (%s)\n", csv, strerror(errno));
		exit(EXIT_FAILURE);
	}
	fseek(fp, 0, SEEK_END);
	if (ftell(fp) == 0)
		fprintf(fp, "entrada,modo,hilos,bloque,N,K,M,P,s,semilla,monomios_gradiente,t_entrada,t_derivacion,t_paso3,variante,reparto,lugares,afinidad,t_inicializacion,t_cpu_gpu,t_kernel,t_gpu_cpu\n");

	fprintf(fp, "%s,%lu,%lu,%lu,%lu,%lu,%lu,%lu,", gen != NULL ? "generado" : fichero,
	        mode, th, blockSize, f->num_variables, f->num_polinomios, f->num_monomios, pts->num_puntos);
	if (gen != NULL)
		fprintf(fp, "%lu,%u,", gen->vars_por_monomio, gen->semilla);
	else
		fprintf(fp, ",,");
	fprintf(fp, "%lu,%.6f,%.6f,%.6f,%s", g->num_monomios, t_entrada, t_derivacion, t_paso3, variante);
	if (mode == MODO_OPENMP) {
		escribir_variable_omp(fp, "OMP_SCHEDULE");
		escribir_variable_omp(fp, "OMP_PLACES");
		escribir_variable_omp(fp, "OMP_PROC_BIND");
	} else
		fprintf(fp, ",-,-,-");
	if (mode == MODO_GPU)
		fprintf(fp, ",%.6f,%.6f,%.6f,%.6f\n", t_inicializacion, tgpu->t_cpu_gpu, tgpu->t_kernel, tgpu->t_gpu_cpu);
	else
		fprintf(fp, ",-,-,-,-\n");
	fclose(fp);
}

int main (int argc, char **argv){

	char c;
	int i, data_print = 0, unir_bucles = 0, comparar = 0, correcto = 1, vecinos = VECINOS_POR_DEFECTO;
	TYPE_DATA mode, blockSize, th, th_interno = 0;
	char variante[MAX_CADENA] = "-";	// versión de OpenMP o de la GPU, para el CSV
	const char *fichero = NULL, *texto_generador = NULL, *fichero_csv = NULL;
	ParametrosGenerador gen;
	Polinomios funciones, derivadas;
	Puntos puntos;
	type_data *resultado = NULL, *referencia;
	double time_init, time_end = 0, tiempo_entrada, tiempo_derivacion, tiempo_inicializacion = 0;
	TiemposGPU tgpu = {0, 0, 0};

	mode = MODO_SECUENCIAL;
	th = HILOS_POR_DEFECTO;
	blockSize = TAM_BLOQUE_POR_DEFECTO;
	// Cada opción es una letra precedida de '-'. Las opciones -f, -g, -c, -m, -t,
	// -b y -k llevan su valor en el argumento siguiente.
	for (i = 1; i < argc; i++) {
		c = (argv[i][0] == '-' && strlen(argv[i]) == 2) ? argv[i][1] : 0;
		if (c == 'f' || c == 'g' || c == 'c' || c == 'm' || c == 't' || c == 'b' || c == 'k') {
			if (i + 1 >= argc) {
				fprintf(stderr, "Falta el valor de la opción %s\n", argv[i]);
				return 1;
			}
			i++;
		}
		switch (c) {
			case 'f':
				fichero = argv[i];
				break;
			case 'g':
				texto_generador = argv[i];
				break;
			case 'c':
				fichero_csv = argv[i];
				break;
			case 'm':
				mode = (TYPE_DATA) atol(argv[i]);
				break;
			case 't':
				if (!leer_hilos(argv[i], &th, &th_interno)) {
					fprintf(stderr, "Valor de -t no válido: %s (se esperaba HILOS o EXTxINT, por ejemplo 12 o 3x4)\n", argv[i]);
					return 1;
				}
				break;
			case 'b':
				blockSize = (TYPE_DATA) atol(argv[i]);
				break;
			case 'k':
				vecinos = atoi(argv[i]);
				break;
			case 'u':
				unir_bucles = 1;
				break;
			case 'r':
				comparar = 1;
				break;
			case 'd':
				data_print = 1;
				break;
			case 'v':
				printf("algorithm Calculation v.1.0\n\n");
				return 0;
			case 'h':
			case '?':
				mostrar_uso(argv[0]);
				return 0;
			default:
				fprintf(stderr, "Opción desconocida: %s\n", argv[i]);
				mostrar_uso(argv[0]);
				return 1;
		}
	}
	if ((fichero == NULL) == (texto_generador == NULL)) {
		fprintf(stderr, "Hay que indicar la entrada con -f FICHERO o con -g N,K,M,P,s,SEMILLA (una de las dos)\n");
		mostrar_uso(argv[0]);
		return 1;
	}
	if (texto_generador != NULL)
		leer_parametros_generador(texto_generador, &gen);
	// El modo se comprueba antes de leer, para no cargar un fichero grande en balde
	if (mode > MODO_GPU) {
		fprintf(stderr, "Wrong mode type: %lu.  Use -h for help.\n", mode);
		return 1;
	}
	if (vecinos != VECINOS_MISMO_PUNTO && vecinos != VECINOS_MISMA_DERIVADA) {
		fprintf(stderr, "Valor de -k no válido: %d (se esperaba 0 o 1)\n", vecinos);
		return 1;
	}
	if (unir_bucles && th_interno > 0) {
		fprintf(stderr, "-u (collapse) usa un solo equipo de hilos: no se combina con -t EXTxINT\n");
		return 1;
	}

	// La entrada (lectura del fichero o generación) se mide aparte: no forma
	// parte del cálculo que se paraleliza
	time_init = wtime();
	if (fichero != NULL)
		leer_entrada(fichero, &funciones, &puntos);
	else
		generar_entrada(&gen, &funciones, &puntos);
	tiempo_entrada = wtime() - time_init;

	// PASOS 1 y 2: derivación simbólica. Se hace una sola vez, en código común a
	// las tres versiones, y se mide aparte: es la parte que no se paraleliza.
	time_init = wtime();
	derivar(&funciones, &derivadas);
	tiempo_derivacion = wtime() - time_init;

	printf("DATA. %lu variables, %lu funciones con %lu monomios en total (%.2f MB), %lu puntos\n",
	       funciones.num_variables, funciones.num_polinomios, funciones.num_monomios,
	       (double) bytes_polinomios(&funciones) / BYTES_POR_MB, puntos.num_puntos);
	printf("DERIVADAS. %lu polinomios, %lu monomios en total (%.2f MB)\n",
	       derivadas.num_polinomios, derivadas.num_monomios, (double) bytes_polinomios(&derivadas) / BYTES_POR_MB);
	printf("Tiempo de entrada (%s): %f seg\n", fichero != NULL ? "lectura" : "generacion", tiempo_entrada);
	printf("Tiempo de derivacion: %f seg\n", tiempo_derivacion);
	if (data_print) {
		printf("\n");
		imprimir_funciones(&funciones);
		imprimir_puntos(&puntos);
		printf("\n");
		imprimir_paso1(&funciones, &derivadas);
		printf("\n");
		imprimir_paso2(&funciones, &derivadas);
	}

	// PASO 3: evaluación de las derivadas en los puntos. Es lo que se paraleliza,
	// y "Tiempo de evaluacion" mide solo esta parte.
	switch (mode) {
		case MODO_SECUENCIAL:
			printf("\nEJECUCION ALGORITHM SEQUENTIAL MODE...\n");
			printf("********************************************************\n");
			time_init = wtime();
			resultado = ejecucion_CPU(&derivadas, &puntos);
			time_end = wtime() - time_init;
			break;
		case MODO_OPENMP:
			if (th_interno > 0)
				snprintf(variante, sizeof(variante), "anidado_%lux%lu", th, th_interno);
			else
				snprintf(variante, sizeof(variante), "%s", unir_bucles ? "collapse" : "puntos");
			printf("\nEJECUCION ALGORITHM OPEN-MP MODE (%lu hilos, %s)...\n", th_interno > 0 ? th * th_interno : th, variante);
			printf("*************************************\n");
			// El número de hilos se fija dentro de cada función, con num_threads
			time_init = wtime();
			if (th_interno > 0)
				resultado = ejecucion_OMP_anidado(&derivadas, &puntos, th, th_interno);
			else if (unir_bucles)
				resultado = ejecucion_OMP_collapse(&derivadas, &puntos, th);
			else
				resultado = ejecucion_OMP(&derivadas, &puntos, th);
			time_end = wtime() - time_init;
			break;
		case MODO_GPU:
			snprintf(variante, sizeof(variante), "%s", vecinos == VECINOS_MISMO_PUNTO ? "punto" : "derivada");
			printf("\n EJECUCION AlGORITHM GPU MODE (bloques de %lu hilos, vecinos por %s)...\n", blockSize, variante);
			printf("*************************************\n");
			// Preparar la GPU se mide aparte: ocurre una vez por ejecución del
			// programa y no depende del tamaño del problema (decisión 22)
			time_init = wtime();
			inicializar_GPU(blockSize);
			tiempo_inicializacion = wtime() - time_init;
			time_init = wtime();
			resultado = ejecucion_GPU(&derivadas, &puntos, blockSize, vecinos, &tgpu);
			time_end = wtime() - time_init;
			printf("Inicializacion de la GPU (aparte): %f seg\n", tiempo_inicializacion);
			printf("Copia CPU -> GPU: %f seg\n", tgpu.t_cpu_gpu);
			printf("Kernel:           %f seg\n", tgpu.t_kernel);
			printf("Copia GPU -> CPU: %f seg\n", tgpu.t_gpu_cpu);
			printf("Reservas y resto: %f seg\n", time_end - tgpu.t_cpu_gpu - tgpu.t_kernel - tgpu.t_gpu_cpu);
			break;
	}
	if (data_print && resultado != NULL) {
		printf("\n");
		imprimir_paso3(&funciones, &puntos, resultado);
	}
	printf("\nTiempo de evaluacion (paso 3): %f seg\n", time_end);
	// Va después de la medida, para que la ejecución de referencia no le deje
	// los datos ya en caché
	if (comparar && resultado != NULL) {
		referencia = ejecucion_CPU(&derivadas, &puntos);
		correcto = comparar_resultados(referencia, resultado, puntos.num_puntos * derivadas.num_polinomios);
		free(referencia);
	}
	if (fichero_csv != NULL && resultado != NULL)
		escribir_fila_csv(fichero_csv, fichero, texto_generador != NULL ? &gen : NULL, mode,
		                  th_interno > 0 ? th * th_interno : th, blockSize,
		                  &funciones, &derivadas, &puntos, tiempo_entrada, tiempo_derivacion, time_end, variante,
		                  &tgpu, tiempo_inicializacion);

	free(resultado);
	liberar_polinomios(&funciones);
	liberar_polinomios(&derivadas);
	liberar_puntos(&puntos);
	return correcto ? 0 : 1;

}

