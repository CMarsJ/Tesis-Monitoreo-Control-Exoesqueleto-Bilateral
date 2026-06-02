import pandas as pd
import matplotlib.pyplot as plt
import matplotlib.patches as mpatches

# Leer datos
data = pd.read_csv("real.txt", sep="\t")

# Ángulos
angulos = [0, 30, 40, 60, 75, 90]

# Extraer datos
valores = [data[col] for col in data.columns]

# Crear figura
plt.figure(figsize=(10,6))

# Boxplot
box = plt.boxplot(valores, positions=angulos, widths=3, patch_artist=True)

# Línea ideal SIN puntos
plt.plot(angulos, angulos, linestyle='--', label='Movimiento ideal')

# Crear leyenda personalizada para cada caja
leyenda_cajas = [
    mpatches.Patch(label=f"{ang}°") for ang in angulos
]

# Agregar leyenda
plt.legend(handles=leyenda_cajas + [plt.Line2D([0], [0], linestyle='--', label='Movimiento ideal')])

# Configuración
plt.xlabel("Ángulo Real (°)")
plt.ylabel("Ángulo Guante (°)")
plt.title("Comparativa ángulo real vs guante")
plt.grid()

plt.show()