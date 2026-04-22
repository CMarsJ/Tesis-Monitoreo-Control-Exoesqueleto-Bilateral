import matplotlib.pyplot as plt
import seaborn as sns
import pandas as pd

# 1. Cargar y transformar datos para Seaborn (Formato Largo)
df = pd.read_csv('Estabilidad.txt', sep='\t')
df.columns = ['0°', '20°', '40°', '53°', '70°', '90°']
df_melted = df.melt(var_name='Ángulo Objetivo', value_name='Medición')

# 2. Configuración estética de alto nivel
plt.figure(figsize=(10, 8))
sns.set_theme(style="white", rc={"axes.facecolor": (0, 0, 0, 0)})

# 3. Crear el gráfico de densidades (Joyplot / Ridgeline)
# Esto crea "montañas" que muestran dónde se concentran tus 200 muestras
pal = sns.cubehelix_palette(6, rot=-.25, light=.7)
g = sns.FacetGrid(df_melted, row="Ángulo Objetivo", hue="Ángulo Objetivo", aspect=9, height=1.2, palette=pal)

# Dibujar las densidades (relleno)
g.map(sns.kdeplot, "Medición", bw_adjust=.5, clip_on=False, fill=True, alpha=1, linewidth=1.5)
# Dibujar la línea de borde
g.map(sns.kdeplot, "Medición", clip_on=False, color="w", lw=2, bw_adjust=.5)
# Dibujar una línea base para cada nivel
g.map(plt.axhline, y=0, lw=2, clip_on=False)

# 4. Refinar la apariencia
g.fig.subplots_adjust(hspace=-.25) # Hace que las montañas se traslapen elegantemente
g.set_titles("")
g.set(yticks=[], ylabel="")
g.despine(bottom=True, left=True)

# Añadir etiquetas a la izquierda
for i, ax in enumerate(g.axes.flat):
    ax.text(-10, 0.02, df.columns[i], fontweight='bold', color=pal[i], ha="right")

plt.suptitle('Perfil de Estabilidad de los Sensores (Distribución de 1200 Muestras)', fontsize=16, y=0.98)
plt.xlabel('Ángulo Medido [°]', fontsize=12)

plt.savefig('Perfil_Estabilidad_Elite.png', dpi=300)
plt.show()