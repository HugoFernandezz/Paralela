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

# medir CSV REPETICIONES MODO HILOS N K M P [OPCIONES...]
# HILOS puede ser 12 o 3x4 (anidado); las opciones de más se pasan al programa.
medir() {
	local csv=$1 reps=$2 modo=$3 hilos=$4 n=$5 k=$6 m=$7 p=$8
	local r
	for ((r = 1; r <= reps; r++)); do
		$EJECUTABLE -g $n,$k,$m,$p,$VARS_POR_MONOMIO,$SEMILLA -m $modo -t $hilos -c $csv "${@:9}" > /dev/null || exit 1
	done
}

# medir_tamanos CSV REPETICIONES MODO HILOS [OPCIONES...]
# Los tres tamaños de referencia: pequeño, mediano y grande.
medir_tamanos() {
	medir $1 $2 $3 $4 100  1 1000  1000 "${@:5}"
	medir $1 $2 $3 $4 300  1 3000  1000 "${@:5}"
	medir $1 $2 $3 $4 1000 1 10000 100  "${@:5}"
}

# entorno_omp REPARTO AFINIDAD
# Fija las variables que lee OpenMP al arrancar el programa. OMP_PLACES=cores
# define un lugar por núcleo; la afinidad dice en qué lugar va cada hilo.
entorno_omp() {
	export OMP_SCHEDULE=$1 OMP_PLACES=cores OMP_PROC_BIND=$2
}

# mediana CSV
# Agrupa las filas por configuración (tamaño, modo, hilos, bloque y columnas de
# OpenMP) y escribe para cada una el número de repeticiones y el mínimo, la
# mediana y el máximo de t_paso3 (columna 14). El mínimo y el máximo muestran
# la dispersión.
mediana() {
	echo "modo,hilos,bloque,N,K,M,P,variante,reparto,lugares,afinidad,repeticiones,min_t_paso3,mediana_t_paso3,max_t_paso3"
	tail -n +2 "$1" | sort -t, -k5,5n -k6,6n -k7,7n -k8,8n -k2,2n -k3,3n -k4,4n -k15,15 -k16,16 -k17,17 -k18,18 -k14,14g | awk -F, '
		function emitir() {
			if (n == 0) return
			m = (n % 2) ? v[(n + 1) / 2] : (v[n / 2] + v[n / 2 + 1]) / 2
			printf "%s,%d,%.6f,%.6f,%.6f\n", clave, n, v[1], m, v[n]
		}
		{
			k = $2 "," $3 "," $4 "," $5 "," $6 "," $7 "," $8 "," $15 "," $16 "," $17 "," $18
			if (k != clave) { emitir(); clave = k; n = 0 }
			v[++n] = $14
		}
		END { emitir() }'
}

# aceleracion CSV_MEDIANA
# Añade el speedup y la eficiencia (speedup / hilos) respecto a la fila
# secuencial (modo 0) del mismo tamaño, que tiene que estar en el fichero.
aceleracion() {
	awk -F, '
		NR == FNR { if ($1 == "0") sec[$4, $5, $6, $7] = $14; next }
		FNR == 1 { print "N,M,P,hilos,variante,reparto,afinidad,mediana_t_paso3,speedup,eficiencia"; next }
		{
			s = sec[$4, $5, $6, $7] / $14
			printf "%s,%s,%s,%s,%s,%s,%s,%s,%.2f,%.2f\n", $4, $6, $7, $2, $8, $9, $11, $14, s, s / $2
		}' "$1" "$1"
}

# resumir NOMBRE: mediana y speedup de resultados/NOMBRE.csv
resumir() {
	mediana $DIR_RESULTADOS/$1.csv > $DIR_RESULTADOS/$1_mediana.csv
	aceleracion $DIR_RESULTADOS/$1_mediana.csv | tee $DIR_RESULTADOS/$1_speedup.csv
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
	# Barridos de OpenMP (fase B1). Todos miden también la versión secuencial,
	# con el mismo ejecutable, para calcular el speedup contra ella.
	omp_hilos)
		# Escalado de 1 a 12 hilos, llenando primero un socket (decisión 18)
		CSV=$DIR_RESULTADOS/omp_hilos.csv
		rm -f $CSV
		medir_tamanos $CSV 5 0 1
		entorno_omp static close
		for ((h = 1; h <= 12; h++)); do
			medir_tamanos $CSV 5 1 $h
		done
		resumir omp_hilos
		;;
	omp_reparto)
		# static, dynamic y guided con los 12 hilos (decisión 16)
		CSV=$DIR_RESULTADOS/omp_reparto.csv
		rm -f $CSV
		medir_tamanos $CSV 5 0 1
		for reparto in static dynamic guided; do
			entorno_omp $reparto close
			medir_tamanos $CSV 5 1 12
		done
		resumir omp_reparto
		;;
	omp_anidado)
		# 12 hilos en total: un nivel, collapse y anidado (decisión 17). 1x12
		# reparte solo las derivadas, la opción B de la decisión 15.
		CSV=$DIR_RESULTADOS/omp_anidado.csv
		rm -f $CSV
		medir_tamanos $CSV 5 0 1
		entorno_omp static close
		medir_tamanos $CSV 5 1 12
		medir_tamanos $CSV 5 1 12 -u
		# spread,close: separa los hilos externos y pone junto a cada uno su equipo
		entorno_omp static spread,close
		for hilos in 1x12 2x6 3x4 4x3 6x2; do
			medir_tamanos $CSV 5 1 $hilos
		done
		resumir omp_anidado
		;;
	omp_afinidad)
		# close llena un socket, spread alterna los dos y false no fija los hilos
		CSV=$DIR_RESULTADOS/omp_afinidad.csv
		rm -f $CSV
		medir_tamanos $CSV 5 0 1
		for afinidad in close spread false; do
			entorno_omp static $afinidad
			for h in 2 4 6 8 12; do
				medir_tamanos $CSV 5 1 $h
			done
		done
		resumir omp_afinidad
		;;
	*)
		echo "Uso: $0 calibracion|referencia|referencia_sistemas|omp_hilos|omp_reparto|omp_anidado|omp_afinidad"
		exit 1
		;;
esac
