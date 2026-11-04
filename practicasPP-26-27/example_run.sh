#!/bin/bash
# Barridos de medición de la práctica. Se ejecutan en luna desde practicasPP-26-27:
#     ./example_run.sh calibracion
# Cada ejecución del programa añade una fila al CSV con -c (decisión 12), y
# este script repite cada configuración las veces indicadas.

# Punto decimal en sort y awk: luna está en español y usaría la coma
export LC_ALL=C

EJECUTABLE=./fichero_ejecutable
DIR_RESULTADOS=resultados
SEMILLA=7		# la misma en todas las medidas: los casos son reproducibles
VARS_POR_MONOMIO=4	# s

# medir CSV REPETICIONES MODO HILOS N K M P
medir() {
	local csv=$1 reps=$2 modo=$3 hilos=$4 n=$5 k=$6 m=$7 p=$8
	local r
	for ((r = 1; r <= reps; r++)); do
		$EJECUTABLE -g $n,$k,$m,$p,$VARS_POR_MONOMIO,$SEMILLA -m $modo -t $hilos -c $csv > /dev/null || exit 1
	done
}

# mediana CSV
# Agrupa las filas por configuración (modo, hilos, bloque, N, K, M, P) y
# escribe para cada una el número de repeticiones y el mínimo, la mediana y
# el máximo de t_paso3 (columna 14). El mínimo y el máximo muestran la dispersión.
mediana() {
	echo "modo,hilos,bloque,N,K,M,P,repeticiones,min_t_paso3,mediana_t_paso3,max_t_paso3"
	tail -n +2 "$1" | sort -t, -k2,2n -k3,3n -k4,4n -k5,5n -k6,6n -k7,7n -k8,8n -k14,14g | awk -F, '
		function emitir() {
			if (n == 0) return
			m = (n % 2) ? v[(n + 1) / 2] : (v[n / 2] + v[n / 2 + 1]) / 2
			printf "%s,%d,%.6f,%.6f,%.6f\n", clave, n, v[1], m, v[n]
		}
		{
			k = $2 "," $3 "," $4 "," $5 "," $6 "," $7 "," $8
			if (k != clave) { emitir(); clave = k; n = 0 }
			v[++n] = $14
		}
		END { emitir() }'
}

mkdir -p $DIR_RESULTADOS
case "$1" in
	calibracion)
		# Una ejecución secuencial por tamaño, con pocos puntos, para estimar
		# el tiempo por punto y elegir después los tamaños de referencia.
		# El gradiente ocupa unos s*M*N*4 bytes: ~1.6 MB, ~14 MB y ~160 MB.
		CSV=$DIR_RESULTADOS/calibracion.csv
		rm -f $CSV
		#     csv  reps modo hilos N    K M     P
		medir $CSV 1    0    1     100  1 1000  200
		medir $CSV 1    0    1     300  1 3000  20
		medir $CSV 1    0    1     1000 1 10000 5
		cat $CSV
		;;
	referencia)
		# Tiempos secuenciales de referencia (fase A4): 5 repeticiones de los
		# tamaños pequeño (gradiente en caché), mediano (en el límite de la L3
		# de un socket) y grande (no cabe en caché). Unos 2 minutos en total.
		CSV=$DIR_RESULTADOS/referencia_secuencial.csv
		rm -f $CSV
		#     csv  reps modo hilos N    K M     P
		medir $CSV 5    0    1     100  1 1000  1000
		medir $CSV 5    0    1     300  1 3000  1000
		medir $CSV 5    0    1     1000 1 10000 100
		mediana $CSV | tee $DIR_RESULTADOS/referencia_secuencial_mediana.csv
		;;
	referencia_sistemas)
		# Jacobiano secuencial de referencia (fase A5): el tamaño mediano con
		# K = 4 funciones y P = 250, el mismo trabajo total que K = 1 con P = 1000.
		CSV=$DIR_RESULTADOS/referencia_sistemas.csv
		rm -f $CSV
		#     csv  reps modo hilos N    K M     P
		medir $CSV 5    0    1     300  4 3000  250
		mediana $CSV | tee $DIR_RESULTADOS/referencia_sistemas_mediana.csv
		;;
	*)
		echo "Uso: $0 calibracion|referencia|referencia_sistemas"
		exit 1
		;;
esac
