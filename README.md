# Proyecto de Grado  
## Sistema de Monitorización y Control de un Exoesqueleto para Rehabilitación de Mano en Pacientes Post-ACV

Este proyecto presenta el diseño e implementación de una solución tecnológica de bajo costo para la rehabilitación motora de la mano en pacientes que han sufrido un accidente cerebrovascular (ACV). El sistema utiliza un enfoque de terapia bilateral, capturando el movimiento de la mano sana para replicarlo en la mano afectada mediante un exoesqueleto.

### 🏥 Contexto y Problemática

El ACV afecta a 15 millones de personas anualmente en el mundo, dejando a 5 millones con secuelas permanentes. En Colombia, es la principal causa de discapacidad. La recuperación funcional de la mano requiere terapias intensivas y repetitivas que promuevan la neuroplasticidad, pero el acceso a estas es limitado por altos costos y falta de supervisión constante
. Este sistema busca democratizar el acceso permitiendo terapias domiciliarias con monitoreo remoto.

### 🧑‍💻 Autores  
- Juan Esteban Pinto Orozco  
- Jose Gabriel Candamil Tellez  
- Carlos Fernando Carreño Jerez  

### 🎯 Objetivo General  
Mejorar un exoesqueleto de mano comercial mediante el diseño e implementación de un sistema bilateral de monitoreo y control de la mano afectada, que permita la apertura y cierre del conjunto de dedos, excepto el pulgar, con el fin de facilitar la rehabilitación robótica en pacientes post-ACV.

### 📑 Objetivos Especificos 
- Definir los principales parámetros de diseño del sistema a mejorar, a partir de reportes de literatura.

- Diseñar e implementar un sistema bilateral basado en sensores comerciales que permita monitorear la posición y fuerza, capturando el movimiento de la mano no parética y evaluando la respuesta de la mano parética.

- Diseñar un sistema de control clásico, que garantice la reproducción de los dos movimientos preestablecidos de la mano no parética en el exoesqueleto. 

- Diseñar una interfaz gráfica intuitiva y funcional que permita la visualización en tiempo real de los datos de monitoreo, facilitando la interacción del usuario con el sistema durante las sesiones de rehabilitación.

- Validar, tanto de forma individual como conjunta, el sistema integral de reeducación del movimiento de la mano parética mediante pruebas en laboratorio que integren las mediciones sensoriales, el control del exoesqueleto y el sistema de monitoreo, garantizando un funcionamiento seguro y eficaz en entornos controlados.

### 🏗️ Arquitectura del Sistema

- El sistema se basa en una arquitectura distribuida de tres subsistemas principales integrados mediante comunicación híbrida:
- Guante Sensorial (Maestro): Captura la dinámica del movimiento mediante unidades de medición inercial (IMU MPU6050).
- Exoesqueleto (Esclavo): Actuación mecánica con cinco actuadores lineales que utilizan un mecanismo de tornillo sin fin para simular trayectorias curvas naturales.
- Interfaz Web: Plataforma de supervisión desarrollada en React con arquitectura serverless (Supabase/PostgreSQL) para visualización y persistencia de datos.

--------------------------------------------------------------------------------
Este proyecto es el resultado de una investigación en colaboración con el grupo CEMOS de la UIS.

--------------------------------------------------------------------------------