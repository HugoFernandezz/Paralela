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
	printf("Uso: %s (-f FICHERO | -g N,K,M,P,s,SEMILLA) [-m MODO] [-t HILOS] [-b BLOQUE] [-c CSV] [-d] [-v] [-h]\n", programa);
	printf("\t<Params>\n");
	printf("\t\t-f FICHERO\tfichero de entrada con las funciones y los puntos\n");
	printf("\t\t-g N,K,M,P,s,SEMILLA\tgenera K funciones de M monomios en N variables\n");
	printf("\t\t\t\t(s variables por monomio) y P puntos aleatorios\n");
	printf("\t\t-c CSV\t\tañade una fila con los tiempos al fichero CSV\n");
	printf("\t\t-m MODO\t\t0 secuencial (por defecto), 1 OpenMP, 2 GPU\n");
	printf("\t\t-t HILOS\thilos de OpenMP (por defecto %d)\n", HILOS_POR_DEFECTO);
	printf("\t\t-b BLOQUE\thilos por bloque en la GPU (por defecto %d)\n", TAM_BLOQUE_POR_DEFECTO);
	printf("\t\t-d\t\tmuestra las funciones y los puntos leídos\n");
	printf("\t\t-v\t\tOutput version information and exit\n");
	printf("\t\t-h\t\tmuestra esta ayuda y termina\n");
}

// Añade una fila al CSV de resultados (decisión 12). Si el fichero está vacío
// o no existe, escribe antes la cabecera. gen es NULL si la entrada es un fichero.
static void escribir_fila_csv(const char *csv, const char *fichero, const ParametrosGenerador *gen,
                              TYPE_DATA mode, TYPE_DATA th, TYPE_DATA blockSize,
                              const Polinomios *f, const Polinomios *g, const Puntos *pts,
                              double t_entrada, double t_derivacion, double t_paso3)
{
	FILE *fp = fopen(csv, "a");
	if (fp == NULL) {
		fprintf(stderr, "Error: no se puede abrir el CSV %s (%s)\n", csv, strerror(errno));
		exit(EXIT_FAILURE);
	}
	fseek(fp, 0, SEEK_END);
	if (ftell(fp) == 0)
		fprintf(fp, "entrada,modo,hilos,bloque,N,K,M,P,s,semilla,monomios_gradiente,t_entrada,t_derivacion,t_paso3\n");

	fprintf(fp, "%s,%lu,%lu,%lu,%lu,%lu,%lu,%lu,", gen != NULL ? "generado" : fichero,
	        mode, th, blockSize, f->num_variables, f->num_polinomios, f->num_monomios, pts->num_puntos);
	if (gen != NULL)
		fprintf(fp, "%lu,%u,", gen->vars_por_monomio, gen->semilla);
	else
		fprintf(fp, ",,");
	fprintf(fp, "%lu,%.6f,%.6f,%.6f\n", g->num_monomios, t_entrada, t_derivacion, t_paso3);
	fclose(fp);
}

int main (int argc, char **argv){

	char c;
	int i, data_print = 0;
	TYPE_DATA mode, blockSize, th;
	const char *fichero = NULL, *texto_generador = NULL, *fichero_csv = NULL;
	ParametrosGenerador gen;
	Polinomios funciones, derivadas;
	Puntos puntos;
	type_data *resultado = NULL;
	double time_init, time_end = 0, tiempo_entrada, tiempo_derivacion;

	mode = MODO_SECUENCIAL;
	th = HILOS_POR_DEFECTO;
	blockSize = TAM_BLOQUE_POR_DEFECTO;
	// Cada opción es una letra precedida de '-'. Las opciones -f, -g, -c, -m, -t
	// y -b llevan su valor en el argumento siguiente.
	for (i = 1; i < argc; i++) {
		c = (argv[i][0] == '-' && strlen(argv[i]) == 2) ? argv[i][1] : 0;
		if (c == 'f' || c == 'g' || c == 'c' || c == 'm' || c == 't' || c == 'b') {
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
				th = (TYPE_DATA) atol(argv[i]);
				break;
			case 'b':
				blockSize = (TYPE_DATA) atol(argv[i]);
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
			printf("\nEJECUCION ALGORITHM OPEN-MP MODE (%lu hilos)...\n", th);
			printf("*************************************\n");
			//omp_set_num_threads(th); //aqui o dentro de la funcion
			time_init = wtime();
			//resultado = ejecucion_OMP(....th);
			time_end = wtime() - time_init;
			printf("Pendiente: la version OpenMP se implementa en la parte B\n");
			break;
		case MODO_GPU:
			printf("\n EJECUCION AlGORITHM GPU MODE (bloques de %lu hilos)...\n", blockSize);
			printf("*************************************\n");
			time_init = wtime();
			//resultado = ejecucion_GPU(datos, blocksize..........
			time_end = wtime() - time_init;
			printf("Pendiente: la version CUDA se implementa en la parte B\n");
			break;
	}
	if (data_print && resultado != NULL) {
		printf("\n");
		imprimir_paso3(&funciones, &puntos, resultado);
	}
	printf("\nTiempo de evaluacion (paso 3): %f seg\n", time_end);
	if (fichero_csv != NULL && resultado != NULL)
		escribir_fila_csv(fichero_csv, fichero, texto_generador != NULL ? &gen : NULL, mode, th, blockSize,
		                  &funciones, &derivadas, &puntos, tiempo_entrada, tiempo_derivacion, time_end);

	free(resultado);
	liberar_polinomios(&funciones);
	liberar_polinomios(&derivadas);
	liberar_puntos(&puntos);
	return 0;

}

