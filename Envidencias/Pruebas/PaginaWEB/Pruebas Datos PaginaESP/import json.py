import matplotlib.pyplot as plt

# Datos
raw = [
4.1,8.5,18.7,34.0,43.3,52.3,58.5,62.1,63.2,63.9,55.0,44.3,27.3,18.2,11.2,3.3,2.5,
10.5,24.3,34.0,42.3,48.5,53.4,56.8,60.5,64.3,64.3,64.0,52.2,28.1,16.1,7.1,3.0,7.5,7.4,
24.8,41.1,51.7,55.1,58.0,61.9,60.7,60.8,47.3,26.5,9.9,5.0
]

final = [
4.6,7.1,16.7,32.6,58.9,84.1,90,90,90,90,90,61.6,34.1,10.3,3,0,0,
0,5.5,32.7,56.0,73.3,87.1,90,90,90,90,90,83.6,48.2,16.4,3.3,0,0,0,
7.1,52.6,82.2,90,90,90,90,90,69.9,11.7,0,0
]

# Eje X (muestras)
x = list(range(1, len(raw)+1))

# Crear figura
plt.figure(figsize=(12,6))

# Graficar señales
plt.plot(x, raw, linestyle='--', label='Señal RAW')
plt.plot(x, final, linewidth=2, label='Señal FINAL (saturada)')

# Líneas divisorias de ciclos (aproximadas)
plt.axvline(x=17, linestyle=':', label='Fin ciclo 1')
plt.axvline(x=35, linestyle=':', label='Fin ciclo 2')

# Límites
plt.ylim(0, 100)

# Etiquetas
plt.title('Apertura y Cierre de Mano (3 Ciclos)')
plt.xlabel('Muestra')
plt.ylabel('Ángulo (°)')

# Leyenda
plt.legend()

# Grid
plt.grid()

plt.tight_layout()
plt.show()