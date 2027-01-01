#include "definitions.h"
#include "wtime.h"
#include "type.h"
#include "energy_cuda.h"
#include "fichero_common.h"
#include "fichero_gpu.h"
#include <limits.h>

#define MS_POR_SEGUNDO 1000.0

// Toda llamada a CUDA devuelve un código de error, que se ignoraría sin avisar.
// La macro añade al mensaje la llamada que ha fallado (#llamada) y su línea.
#define COMPROBAR(llamada) comprobar_cuda((llamada), #llamada, __LINE__)

static void comprobar_cuda(cudaError_t error, const char *llamada, int linea)
{
	if (error != cudaSuccess) {
		fprintf(stderr, "Error de CUDA en fichero_gpu.cu:%d, %s: %s\n", linea, llamada, cudaGetErrorString(error));
		exit(EXIT_FAILURE);
	}
}

// PASO 3 en la GPU. Cada hilo calcula un único valor: la derivada d en el punto
// p (decisión 19). Es el cuerpo de los dos bucles externos de ejecucion_CPU().
// En un sistema de K funciones, d recorre las K·N derivadas del Jacobiano, con
// d = k*N + j para la función k y la variable j: un solo lanzamiento calcula el
// sistema entero (decisión 25). Con K = 1 es el gradiente.
// No hay carreras: cada hilo escribe solo en la posición de su par (p, d).
// g y pts llegan por copia, y sus punteros apuntan a memoria de la GPU.
__global__ void kernel_gradiente(Polinomios g, Puntos pts, type_data *resultado, int vecinos)
{
	TYPE_DATA N = g.num_variables, D = g.num_polinomios, P = pts.num_puntos, p, d, r;
	TYPE_DATA id = (TYPE_DATA) blockIdx.x * blockDim.x + threadIdx.x;	// número global del hilo

	// El último bloque puede tener más hilos que valores quedan por calcular
	if (id >= P * D)
		return;
	if (vecinos == VECINOS_MISMO_PUNTO) {
		// Derivadas seguidas del mismo punto, el orden de collapse(2) en OpenMP
		// (decisión 20). Cada hilo lee monomios distintos.
		p = id / D;
		d = id % D;
	} else {
		// Puntos seguidos de la misma derivada: los hilos vecinos leen los mismos
		// monomios y dan las mismas vueltas a los bucles, así que no divergen
		d = id / P;
		p = id % P;
	}

	const type_data *x = &pts.coord[p * N];	// coordenadas del punto p
	type_data suma = 0;
	for (r = g.inicio[d]; r < g.inicio[d + 1]; r++)
		suma += valor_monomio(&g, r, x);
	resultado[p * D + d] = suma;	// la misma posición que en la CPU
}

// Reserva memoria en la GPU. Un polinomio nulo tiene 0 monomios: se pide al
// menos 1 byte para no depender de lo que haga cudaMalloc con tamaño 0.
static void *reservar_gpu(size_t bytes)
{
	void *p = NULL;
	COMPROBAR(cudaMalloc(&p, bytes > 0 ? bytes : 1));
	return p;
}

static void copiar_a_gpu(void *destino, const void *origen, size_t bytes)
{
	if (bytes > 0)
		COMPROBAR(cudaMemcpy(destino, origen, bytes, cudaMemcpyHostToDevice));
}

static double segundos_entre(cudaEvent_t inicio, cudaEvent_t fin)
{
	float ms = 0;
	COMPROBAR(cudaEventElapsedTime(&ms, inicio, fin));
	return ms / MS_POR_SEGUNDO;
}

void inicializar_GPU(TYPE_DATA tam_bloque)
{
	cudaDeviceProp propiedades;
	int dispositivo = 0;
	Polinomios g_vacio;
	Puntos pts_vacio;

	COMPROBAR(cudaGetDevice(&dispositivo));
	COMPROBAR(cudaGetDeviceProperties(&propiedades, dispositivo));
	if (tam_bloque < 1 || tam_bloque > (TYPE_DATA) propiedades.maxThreadsPerBlock) {
		fprintf(stderr, "Tamaño de bloque no válido: %lu (entre 1 y %d)\n", tam_bloque, propiedades.maxThreadsPerBlock);
		exit(EXIT_FAILURE);
	}
	// El primer uso de la GPU crea el contexto y puede cargar entonces el kernel.
	// Se lanza una vez con 0 puntos, sin nada que calcular, para que ese coste
	// no se cuente después como tiempo de cálculo.
	memset(&g_vacio, 0, sizeof(g_vacio));
	memset(&pts_vacio, 0, sizeof(pts_vacio));
	kernel_gradiente<<<1, 1>>>(g_vacio, pts_vacio, NULL, VECINOS_MISMO_PUNTO);
	COMPROBAR(cudaGetLastError());
	COMPROBAR(cudaDeviceSynchronize());
}

type_data *ejecucion_GPU(const Polinomios *g, const Puntos *pts, TYPE_DATA tam_bloque, int vecinos, TiemposGPU *tiempos)
{
	TYPE_DATA N = g->num_variables, D = g->num_polinomios, M = g->num_monomios, P = pts->num_puntos;
	TYPE_DATA num_bloques = (P * D + tam_bloque - 1) / tam_bloque;	// división redondeada hacia arriba
	size_t bytes_resultado = P * D * sizeof(type_data);
	type_data *resultado = (type_data *) reservar_memoria(bytes_resultado, "el resultado"), *resultado_gpu;
	Polinomios g_gpu = *g;		// mismos tamaños; los punteros se sustituyen
	Puntos pts_gpu = *pts;
	cudaEvent_t inicio, tras_envio, tras_kernel, tras_recogida;

	if (num_bloques > INT_MAX) {
		fprintf(stderr, "Demasiados bloques para la GPU: %lu. Usa un bloque mayor con -b\n", num_bloques);
		exit(EXIT_FAILURE);
	}

	// 1. Reservas en la GPU (decisión 21: todo en memoria global)
	g_gpu.inicio = (TYPE_DATA *) reservar_gpu((D + 1) * sizeof(TYPE_DATA));
	g_gpu.coef = (type_data *) reservar_gpu(M * sizeof(type_data));
	g_gpu.exp = (int *) reservar_gpu(M * N * sizeof(int));
	pts_gpu.coord = (type_data *) reservar_gpu(P * N * sizeof(type_data));
	resultado_gpu = (type_data *) reservar_gpu(bytes_resultado);

	// Un evento es una marca de tiempo que pone la propia GPU al llegar a ella.
	// Hace falta porque el lanzamiento del kernel es asíncrono: la CPU sigue sin
	// esperar, y wtime() mediría solo lo que se tarda en lanzarlo.
	COMPROBAR(cudaEventCreate(&inicio));
	COMPROBAR(cudaEventCreate(&tras_envio));
	COMPROBAR(cudaEventCreate(&tras_kernel));
	COMPROBAR(cudaEventCreate(&tras_recogida));

	// 2. Copia CPU -> GPU
	COMPROBAR(cudaEventRecord(inicio));
	copiar_a_gpu(g_gpu.inicio, g->inicio, (D + 1) * sizeof(TYPE_DATA));
	copiar_a_gpu(g_gpu.coef, g->coef, M * sizeof(type_data));
	copiar_a_gpu(g_gpu.exp, g->exp, M * N * sizeof(int));
	copiar_a_gpu(pts_gpu.coord, pts->coord, P * N * sizeof(type_data));
	COMPROBAR(cudaEventRecord(tras_envio));

	// 3. Cálculo: num_bloques bloques de tam_bloque hilos. El lanzamiento no
	// devuelve nada, así que su error se consulta aparte
	kernel_gradiente<<<(unsigned int) num_bloques, (unsigned int) tam_bloque>>>(g_gpu, pts_gpu, resultado_gpu, vecinos);
	COMPROBAR(cudaGetLastError());
	COMPROBAR(cudaEventRecord(tras_kernel));

	// 4. Copia GPU -> CPU. cudaMemcpy espera a que termine el kernel
	COMPROBAR(cudaMemcpy(resultado, resultado_gpu, bytes_resultado, cudaMemcpyDeviceToHost));
	COMPROBAR(cudaEventRecord(tras_recogida));
	COMPROBAR(cudaEventSynchronize(tras_recogida));

	tiempos->t_cpu_gpu = segundos_entre(inicio, tras_envio);
	tiempos->t_kernel = segundos_entre(tras_envio, tras_kernel);
	tiempos->t_gpu_cpu = segundos_entre(tras_kernel, tras_recogida);

	// 5. Liberación
	COMPROBAR(cudaEventDestroy(inicio));
	COMPROBAR(cudaEventDestroy(tras_envio));
	COMPROBAR(cudaEventDestroy(tras_kernel));
	COMPROBAR(cudaEventDestroy(tras_recogida));
	COMPROBAR(cudaFree(g_gpu.inicio));
	COMPROBAR(cudaFree(g_gpu.coef));
	COMPROBAR(cudaFree(g_gpu.exp));
	COMPROBAR(cudaFree(pts_gpu.coord));
	COMPROBAR(cudaFree(resultado_gpu));
	return resultado;
}
