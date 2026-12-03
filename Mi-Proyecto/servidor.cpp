#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <csignal>

using namespace std;

#define INVALID_SOCKET -1
#define CLOSE_SOCKET close

struct Alumno {
    string nombre;
    int edad;
    string matricula;
};

struct DatosAlumno {
    string nombre;
    int edad;
    string matricula;
    bool valido;
};

struct Usuario {
    string username;
    string password;
    string rol;
};

struct Sesion {
    string usuario;
    string rol;
    time_t creada;
};

vector<Alumno> alumnos;
vector<Usuario> usuarios;
map<string, Sesion> sesiones;

map<pair<string, string>, set<string>> permisos;

const string ARCHIVO_ALUMNOS = "usuarios.txt";
const string ARCHIVO_USUARIOS = "cuentas.txt";
const int PUERTO = 8080;

int crearSocketServidor(int puerto);
string leerPeticionCompleta(int cliente);
void enviarRespuesta(int cliente, const string& respuesta);
string extraerMetodo(const string& peticion);
string extraerRuta(const string& peticion);
string extraerCuerpo(const string& peticion);
string extraerCookie(const string& peticion, const string& nombre);
string normalizarRuta(string ruta);
string obtenerMIME(const string& ruta);
string construirRespuesta(int codigo, const string& mime, const string& cuerpo, const string& setCookie = "");
string manejarAPI(const string& peticion, const string& ruta, const string& metodo, const string& cuerpo);
string servirArchivo(const string& ruta);
bool cargarDatos();
bool guardarAlumnos();
string leerArchivo(const string& ruta);
string escaparJSON(const string& s);
string extraerValorJSON(const string& json, const string& clave);
DatosAlumno parsearAlumno(const string& cuerpo);
int buscarPorMatricula(const string& matricula);

void cargarPermisos() {
    auto add = [](const string& ruta, const string& metodo, initializer_list<string> roles) {
        permisos[{ruta, metodo}] = set<string>(roles);
    };

    add("/api/perfil", "GET", {"admin", "maestro", "alumno"});
    add("/api/alumnos", "GET", {"admin", "maestro"});
    add("/api/alumnos", "POST", {"admin"});
    add("/api/alumnos", "PUT", {"admin"});
    add("/api/alumnos", "DELETE", {"admin"});
    
    add("/api/calificaciones", "GET", {"admin", "maestro"});
    add("/api/calificaciones", "POST", {"admin", "maestro"});
    add("/api/eliminarUsuario", "DELETE", {"admin"});
}

bool autorizado(const string& ruta, const string& metodo, const string& rol) {
    auto it = permisos.find({ruta, metodo});
    if (it == permisos.end()) return false;
    return it->second.count(rol) > 0;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    cargarPermisos();
    cargarDatos();

    int servidor = crearSocketServidor(PUERTO);
    if (servidor == INVALID_SOCKET) return 1;

    cout << "Servidor escuchando en http://localhost:" << PUERTO << "\n";

    while (true) {
        sockaddr_in clienteDir;
        socklen_t tam = sizeof(clienteDir);
        int cliente = accept(servidor, (sockaddr*)&clienteDir, &tam);
        if (cliente == INVALID_SOCKET) continue;

        string peticion = leerPeticionCompleta(cliente);
        if (peticion.empty()) {
            CLOSE_SOCKET(cliente);
            continue;
        }

        string metodo = extraerMetodo(peticion);
        string ruta   = normalizarRuta(extraerRuta(peticion));
        string cuerpo = extraerCuerpo(peticion);

        cout << "[REQ] " << metodo << " " << ruta << "\n";

        string respuesta;
        if (ruta.rfind("/api/", 0) == 0) {
            respuesta = manejarAPI(peticion, ruta, metodo, cuerpo);
        } else {
            respuesta = servirArchivo(ruta);
        }

        enviarRespuesta(cliente, respuesta);
        CLOSE_SOCKET(cliente);
    }

    close(servidor);
    return 0;
}

string manejarAPI(const string& peticion, const string& ruta, const string& metodo, const string& cuerpo) {
    if (metodo == "OPTIONS") return construirRespuesta(204, "text/plain", "");

    if (ruta == "/api/login" && metodo == "POST") {
        string user = extraerValorJSON(cuerpo, "usuario");
        string pass = extraerValorJSON(cuerpo, "contrasena");
        
        bool encontrado = false;
        string rol = "";
        for (const auto& u : usuarios) {
            if (u.username == user && u.password == pass) {
                encontrado = true;
                rol = u.rol;
                break;
            }
        }
        
        if (!encontrado) {
            return construirRespuesta(401, "application/json; charset=utf-8", "{\"error\":\"Credenciales inválidas\"}");
        }

        string sessionId = to_string(time(nullptr)) + to_string(rand() % 10000);
        sesiones[sessionId] = {user, rol, time(nullptr)};
        
        string setCookie = "sessionId=" + sessionId + "; Path=/; HttpOnly";
        string json = "{\"ok\":true,\"rol\":\"" + rol + "\",\"usuario\":\"" + user + "\"}";
        return construirRespuesta(200, "application/json; charset=utf-8", json, setCookie);
    }

    if (ruta == "/api/logout" && metodo == "POST") {
        string sessionId = extraerCookie(peticion, "sessionId");
        sesiones.erase(sessionId);
        return construirRespuesta(200, "application/json; charset=utf-8", "{\"ok\":true}", "sessionId=; Path=/; Max-Age=0");
    }

    string sessionId = extraerCookie(peticion, "sessionId");
    if (sessionId.empty() || sesiones.find(sessionId) == sesiones.end()) {
        return construirRespuesta(401, "application/json; charset=utf-8", "{\"error\":\"No autenticado\"}");
    }

    Sesion sesion = sesiones[sessionId];

    string rutaBase = ruta;
    if (ruta.rfind("/api/alumnos/", 0) == 0) rutaBase = "/api/alumnos";

    if (!autorizado(rutaBase, metodo, sesion.rol)) {
        cout << "[403] " << sesion.usuario << " (" << sesion.rol << ") intentó acceder a " << metodo << " " << ruta << "\n";
        return construirRespuesta(403, "application/json; charset=utf-8", "{\"error\":\"Acceso denegado\"}");
    }

    if (ruta == "/api/perfil" && metodo == "GET") {
        string json = "{\"usuario\":\"" + escaparJSON(sesion.usuario) + "\",\"rol\":\"" + escaparJSON(sesion.rol) + "\"}";
        return construirRespuesta(200, "application/json; charset=utf-8", json);
    }

    if (ruta == "/api/alumnos" && metodo == "GET") {
        string json = "[";
        for (size_t i = 0; i < alumnos.size(); i++) {
            const auto& a = alumnos[i];
            if (i > 0) json += ",";
            json += "{\"nombre\":\"" + escaparJSON(a.nombre) + "\",\"edad\":" + to_string(a.edad) + ",\"matricula\":\"" + escaparJSON(a.matricula) + "\"}";
        }
        json += "]";
        return construirRespuesta(200, "application/json; charset=utf-8", json);
    }
    
    if (ruta == "/api/alumnos" && metodo == "POST") {
        DatosAlumno d = parsearAlumno(cuerpo);
        if (!d.valido) return construirRespuesta(400, "application/json; charset=utf-8", "{\"error\":\"Datos inválidos\"}");
        if (buscarPorMatricula(d.matricula) != -1) return construirRespuesta(409, "application/json; charset=utf-8", "{\"error\":\"Matrícula duplicada\"}");

        Alumno nuevo{d.nombre, d.edad, d.matricula};
        alumnos.push_back(nuevo);
        if (!guardarAlumnos()) {
            alumnos.pop_back();
            return construirRespuesta(500, "application/json; charset=utf-8", "{\"error\":\"Error al guardar\"}");
        }
        string json = "{\"nombre\":\"" + escaparJSON(nuevo.nombre) + "\",\"edad\":" + to_string(nuevo.edad) + ",\"matricula\":\"" + escaparJSON(nuevo.matricula) + "\"}";
        return construirRespuesta(201, "application/json; charset=utf-8", json);
    }
    
    if (ruta.rfind("/api/alumnos/", 0) == 0 && metodo == "PUT") {
        string matricula = ruta.substr(13);
        int idx = buscarPorMatricula(matricula);
        if (idx == -1) return construirRespuesta(404, "application/json; charset=utf-8", "{\"error\":\"Alumno no encontrado\"}");

        DatosAlumno d = parsearAlumno(cuerpo);
        if (!d.valido) return construirRespuesta(400, "application/json; charset=utf-8", "{\"error\":\"Datos inválidos\"}");

        Alumno respaldo = alumnos[idx];
        alumnos[idx].nombre = d.nombre;
        alumnos[idx].edad   = d.edad;

        if (!guardarAlumnos()) {
            alumnos[idx] = respaldo;
            return construirRespuesta(500, "application/json; charset=utf-8", "{\"error\":\"Error al guardar\"}");
        }
        string json = "{\"nombre\":\"" + escaparJSON(alumnos[idx].nombre) + "\",\"edad\":" + to_string(alumnos[idx].edad) + ",\"matricula\":\"" + escaparJSON(alumnos[idx].matricula) + "\"}";
        return construirRespuesta(200, "application/json; charset=utf-8", json);
    }
    
    if (ruta.rfind("/api/alumnos/", 0) == 0 && metodo == "DELETE") {
        string matricula = ruta.substr(13);
        int idx = buscarPorMatricula(matricula);
        if (idx == -1) return construirRespuesta(404, "application/json; charset=utf-8", "{\"error\":\"Alumno no encontrado\"}");

        Alumno respaldo = alumnos[idx];
        alumnos.erase(alumnos.begin() + idx);

        if (!guardarAlumnos()) {
            alumnos.insert(alumnos.begin() + idx, respaldo);
            return construirRespuesta(500, "application/json; charset=utf-8", "{\"error\":\"Error al guardar\"}");
        }
        return construirRespuesta(200, "application/json; charset=utf-8", "{\"ok\":true}");
    }

    if (ruta == "/api/eliminarUsuario" && metodo == "DELETE") {
        return construirRespuesta(200, "application/json; charset=utf-8", "{\"ok\":true,\"msg\":\"Usuario eliminado (simulación)\"}");
    }
    
    if (ruta == "/api/calificaciones" && metodo == "GET") {
        return construirRespuesta(200, "application/json; charset=utf-8", "{\"calificaciones\":[{\"materia\":\"Mate\",\"nota\":10}]}");
    }

    return construirRespuesta(404, "application/json; charset=utf-8", "{\"error\":\"Ruta no encontrada\"}");
}

int crearSocketServidor(int puerto) {
    int servidor = socket(AF_INET, SOCK_STREAM, 0);
    if (servidor == INVALID_SOCKET) return INVALID_SOCKET;
    int opt = 1;
    setsockopt(servidor, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));
    sockaddr_in dir;
    memset(&dir, 0, sizeof(dir));
    dir.sin_family = AF_INET;
    dir.sin_addr.s_addr = INADDR_ANY;
    dir.sin_port = htons(puerto);
    if (bind(servidor, (sockaddr*)&dir, sizeof(dir)) != 0) return INVALID_SOCKET;
    if (listen(servidor, 10) != 0) return INVALID_SOCKET;
    return servidor;
}

string leerPeticionCompleta(int cliente) {
    string peticion;
    char buffer[4096];
    while (peticion.find("\r\n\r\n") == string::npos) {
        int n = recv(cliente, buffer, sizeof(buffer), 0);
        if (n <= 0) return peticion;
        peticion.append(buffer, n);
    }
    size_t posFin = peticion.find("\r\n\r\n");
    string cabeceras = peticion.substr(0, posFin);
    int contentLength = 0;
    size_t p = cabeceras.find("Content-Length:");
    if (p != string::npos) {
        size_t fin = cabeceras.find("\r\n", p);
        if (fin == string::npos) fin = cabeceras.size();
        string valor = cabeceras.substr(p + 15, fin - (p + 15));
        try { contentLength = stoi(valor); } catch (...) {}
    }
    size_t bodyInicio = posFin + 4;
    while (peticion.size() - bodyInicio < (size_t)contentLength) {
        int n = recv(cliente, buffer, sizeof(buffer), 0);
        if (n <= 0) break;
        peticion.append(buffer, n);
    }
    return peticion;
}

void enviarRespuesta(int cliente, const string& respuesta) {
    send(cliente, respuesta.c_str(), respuesta.length(), 0);
}

string extraerMetodo(const string& peticion) {
    size_t fin = peticion.find("\r\n");
    string primera = peticion.substr(0, fin);
    size_t p = primera.find(' ');
    return (p != string::npos) ? primera.substr(0, p) : "";
}

string extraerRuta(const string& peticion) {
    size_t fin = peticion.find("\r\n");
    string primera = peticion.substr(0, fin);
    size_t p1 = primera.find(' ');
    if (p1 == string::npos) return "/";
    size_t p2 = primera.find(' ', p1 + 1);
    if (p2 == string::npos) return "/";
    return primera.substr(p1 + 1, p2 - p1 - 1);
}

string extraerCuerpo(const string& peticion) {
    size_t pos = peticion.find("\r\n\r\n");
    return (pos != string::npos) ? peticion.substr(pos + 4) : "";
}

string extraerCookie(const string& peticion, const string& nombre) {
    size_t pos = peticion.find("Cookie:");
    if (pos == string::npos) return "";
    size_t fin = peticion.find("\r\n", pos);
    string linea = peticion.substr(pos + 7, fin - pos - 7);
    size_t p = linea.find(nombre + "=");
    if (p == string::npos) return "";
    size_t ini = p + nombre.length() + 1;
    size_t finVal = linea.find(';', ini);
    if (finVal == string::npos) finVal = linea.length();
    return linea.substr(ini, finVal - ini);
}

string normalizarRuta(string ruta) {
    size_t q = ruta.find('?');
    if (q != string::npos) ruta = ruta.substr(0, q);
    size_t h = ruta.find('#');
    if (h != string::npos) ruta = ruta.substr(0, h);
    if (ruta == "/" || ruta.empty()) ruta = "/index.html";
    return ruta;
}

string obtenerMIME(const string& ruta) {
    if (ruta.size() >= 5 && ruta.substr(ruta.size() - 5) == ".html") return "text/html; charset=utf-8";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".css")  return "text/css; charset=utf-8";
    if (ruta.size() >= 3 && ruta.substr(ruta.size() - 3) == ".js")   return "application/javascript; charset=utf-8";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".png")  return "image/png";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".gif")  return "image/gif";
    return "text/plain; charset=utf-8";
}

string construirRespuesta(int codigo, const string& mime, const string& cuerpo, const string& setCookie) {
    string estado = "200 OK";
    if (codigo == 201) estado = "201 Created";
    else if (codigo == 400) estado = "400 Bad Request";
    else if (codigo == 401) estado = "401 Unauthorized";
    else if (codigo == 403) estado = "403 Forbidden";
    else if (codigo == 404) estado = "404 Not Found";
    else if (codigo == 409) estado = "409 Conflict";
    else if (codigo == 500) estado = "500 Internal Server Error";
    else if (codigo == 204) estado = "204 No Content";

    string resp = "HTTP/1.1 " + estado + "\r\n";
    resp += "Content-Type: " + mime + "\r\n";
    resp += "Content-Length: " + to_string(cuerpo.size()) + "\r\n";
    if (!setCookie.empty()) resp += "Set-Cookie: " + setCookie + "\r\n";
    resp += "Connection: close\r\n\r\n";
    resp += cuerpo;
    return resp;
}

string servirArchivo(const string& ruta) {
    if (ruta.find("..") != string::npos) return construirRespuesta(400, "text/plain", "Ruta no permitida");
    string archivo = ruta.substr(1);
    string contenido = leerArchivo(archivo);
    if (contenido.empty()) contenido = leerArchivo("Public/" + archivo);
    if (contenido.empty()) return construirRespuesta(404, "text/html", "<h1>404 - No encontrado</h1>");
    return construirRespuesta(200, obtenerMIME(archivo), contenido);
}

bool cargarDatos() {
    alumnos.clear();
    ifstream f1(ARCHIVO_ALUMNOS);
    string linea;
    while (getline(f1, linea)) {
        if (linea.empty()) continue;
        stringstream ss(linea);
        string nombre, edadStr, matricula;
        if (getline(ss, nombre, '|') && getline(ss, edadStr, '|') && getline(ss, matricula)) {
            alumnos.push_back({nombre, atoi(edadStr.c_str()), matricula});
        }
    }
    f1.close();

    usuarios.clear();
    ifstream f2(ARCHIVO_USUARIOS);
    bool vacio = true;
    while (getline(f2, linea)) {
        if (linea.empty()) continue;
        vacio = false;
        stringstream ss(linea);
        string u, p, r;
        if (getline(ss, u, '|') && getline(ss, p, '|') && getline(ss, r)) {
            usuarios.push_back({u, p, r});
        }
    }
    f2.close();

    if (vacio) {
        usuarios.push_back({"admin", "123", "admin"});
        usuarios.push_back({"maestro", "123", "maestro"});
        usuarios.push_back({"alumno", "123", "alumno"});
        ofstream f3(ARCHIVO_USUARIOS);
        for (const auto& u : usuarios) f3 << u.username << "|" << u.password << "|" << u.rol << "\n";
        f3.close();
    }
    return true;
}

bool guardarAlumnos() {
    ofstream archivo(ARCHIVO_ALUMNOS);
    if (!archivo.is_open()) return false;
    for (const auto& a : alumnos) archivo << a.nombre << "|" << a.edad << "|" << a.matricula << "\n";
    archivo.close();
    return !archivo.fail();
}

string leerArchivo(const string& ruta) {
    ifstream archivo(ruta, ios::binary);
    if (!archivo.is_open()) return "";
    ostringstream ss;
    ss << archivo.rdbuf();
    return ss.str();
}

string escaparJSON(const string& s) {
    string r;
    for (char c : s) {
        if (c == '"') r += "\\\"";
        else if (c == '\\') r += "\\\\";
        else r += c;
    }
    return r;
}

string extraerValorJSON(const string& json, const string& clave) {
    string patron = "\"" + clave + "\"";
    size_t pos = json.find(patron);
    if (pos == string::npos) return "";
    size_t dosPuntos = json.find(':', pos + patron.length());
    if (dosPuntos == string::npos) return "";
    size_t i = dosPuntos + 1;
    while (i < json.length() && (json[i] == ' ' || json[i] == '\t')) i++;
    if (json[i] == '"') {
        i++;
        string valor;
        while (i < json.length() && json[i] != '"') valor += json[i++];
        return valor;
    } else {
        string valor;
        while (i < json.length() && json[i] != ',' && json[i] != '}') valor += json[i++];
        return valor;
    }
}

DatosAlumno parsearAlumno(const string& cuerpo) {
    DatosAlumno d;
    d.valido = false;
    d.nombre = extraerValorJSON(cuerpo, "nombre");
    d.matricula = extraerValorJSON(cuerpo, "matricula");
    string edadStr = extraerValorJSON(cuerpo, "edad");
    if (d.nombre.empty() || d.matricula.empty() || edadStr.empty()) return d;
    for (char c : edadStr) if (!isdigit(c)) return d;
    d.edad = atoi(edadStr.c_str());
    if (d.edad <= 0) return d;
    d.valido = true;
    return d;
}

int buscarPorMatricula(const string& matricula) {
    for (size_t i = 0; i < alumnos.size(); i++) {
        if (alumnos[i].matricula == matricula) return (int)i;
    }
    return -1;
}