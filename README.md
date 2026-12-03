# 🎓 Sistema de Control de Acceso y Roles (RBAC) - C++ & Web

¡Bienvenido al sistema de administración escolar! Este proyecto implementa un **CRUD completo** con un sistema avanzado de **Autenticación y Autorización basado en Roles (RBAC)**.

El servidor backend está construido en **C++** (utilizando sockets puros) y el frontend en **HTML, CSS y JavaScript**.

Este repositorio corresponde a la **Actividad 39: Roles y autorización**, donde se ha añadido seguridad perimetral para asegurar que solo los usuarios con los permisos adecuados puedan acceder a rutas específicas.

---

## 🚀 Características Principales

* **Autenticación Segura:** Sistema de Login que genera una sesión mediante Cookies (`HttpOnly`).
* **Autorización por Roles (RBAC):** Tres roles definidos (`admin`, `maestro`, `alumno`) con diferentes niveles de acceso.
* **Matriz de Permisos:** Control centralizado de qué rol puede acceder a qué ruta y método HTTP.
* **Protección de Rutas:** Respuestas HTTP correctas dependiendo del estado:
  * `401 Unauthorized`: Si no hay sesión o es inválida.
  * `403 Forbidden`: Si hay sesión pero el rol no tiene permiso.
* **Frontend Adaptativo (UX):** La interfaz de usuario oculta botones y opciones que el rol activo no puede utilizar.
* **Logs de Auditoría:** El servidor registra en consola los intentos de acceso denegados.

---

## 🏗️ Arquitectura y Roles

El servidor evalúa cada petición en el siguiente orden:
1. ¿La ruta es pública? (Ej. `/api/login`).
2. ¿El usuario tiene una sesión válida en su Cookie?
3. ¿El rol de la sesión está autorizado para esta ruta y método en la matriz de permisos?
4. Si todo es correcto, se procesa la petición.

### Matriz de Permisos

| Ruta | Método | Admin | Maestro | Alumno | Descripción |
| :--- | :--- | :---: | :---: | :---: | :--- |
| `/api/login` | POST | ✅ | ✅ | ✅ | Iniciar sesión (Público) |
| `/api/logout` | POST | ✅ | ✅ | ✅ | Cerrar sesión |
| `/api/perfil` | GET | ✅ | ✅ | ✅ | Ver datos propios |
| `/api/alumnos` | GET | ✅ | ✅ | ❌ | Ver lista de alumnos |
| `/api/alumnos` | POST/PUT/DELETE | ✅ | ❌ | ❌ | Gestionar alumnos |
| `/api/calificaciones` | GET/POST | ✅ | ✅ | ❌ | Gestionar calificaciones |
| `/api/eliminarUsuario` | DELETE | ✅ | ❌ | ❌ | Eliminar cuentas |

---

## 📂 Estructura del Proyecto

```text
Mi-Proyecto/
│
├── servidor.cpp       # Código fuente del servidor (Sockets + RBAC)
├── servidor           # Ejecutable compilado
├── usuarios.txt       # Base de datos de Alumnos (CRUD)
├── cuentas.txt        # Base de datos de Usuarios y Roles (se crea solo)
│
├── index.html         # Pantalla de Inicio de Sesión (Login)
├── panel.html         # Panel de control (Botones adaptados al rol)
├── styless.css        # Estilos, diseño y fondo animado
│
├── mi.png             # Logo del sistema
└── fondo.gif          # Imagen de fondo
