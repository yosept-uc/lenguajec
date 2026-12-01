
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <float.h>
#include <stdint.h>
#include <time.h>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/stat.h>
#define ORIENTAVIDA_POSIX 1
#endif
#ifdef _WIN32
#include <windows.h>
#endif


/* ========================================================================== */
/* MÓDULO 1: PROYECTO DE VIDA 2.1 CON ORIENTACIÓN (prefijo pv_ / PV_)         */
/* ========================================================================== */

/* ------------------------------ CONSTANTES ------------------------------ */

#define PV_N_RIASEC       6
#define PV_N_BIG5         5
#define PV_N_PERFIL       (PV_N_RIASEC + PV_N_BIG5)
#define PV_N_COMP         5
#define PV_N_CARRERAS     11
#define PV_N_ESC          11
#define PV_MAX_CASOS      500
#define PV_K_VECINOS      3
#define PV_N_SESIONES_REC 5
#define PV_MAX_DET        12

#define PV_ALIAS_MAX      20
#define PV_RUTA_MAX       128
#define PV_RAW_MAX        8192
#define PV_EMO_MAX        4096

#define PV_ARCH_CASOS "casos_vocacionales.csv"
#define PV_ARCH_EVID  "evidencia_pre_post.csv"

/* Pesos y umbrales. Son decisiones de DISENO, no valores calibrados con
 * datos: deben revisarse si se dispone de evidencia local. */
#define PV_PESO_TEST       0.65  /* peso del test directo en el RIASEC         */
#define PV_PESO_TEXTO      0.35  /* peso del analisis de texto (suma 1.0)      */
#define PV_TXT_SAT         4     /* palabras distintas que saturan un tipo     */
#define PV_PLANO_RIASEC    0.15  /* diferencia max-min bajo la cual el perfil
                                 se considera "parejo"                      */
#define PV_W_PERS_BASE     0.1   /* peso minimo de la personalidad             */
#define PV_W_PERS_PASO     0.1   /* incremento por cada nivel 1..5 (0.1..0.5)  */
#define PV_BONO_DECLARADA  0.05  /* si coincide con una carrera que escribio   */
#define PV_BONO_VECINO     0.03  /* por cada vecino (caso previo) que la elige */
#define PV_AJUSTE_GUSTO    0.10  /* reorden por gusto en las simulaciones      */
#define PV_PTS_ACIERTO     10
#define PV_PTS_PARTICIPA   3
#define PV_CORTE_MEDIO     34    /* terciles de la escala 0..100 (orientativo) */
#define PV_CORTE_ALTO      67
#define PV_UMBRAL_CAMBIO   10    /* cambio minimo (puntos) para decir
                                 "mejoro" o "empeoro"                       */
#define PV_TONO_UMBRAL     0.25  /* |tono| a partir del cual se informa        */
#define PV_NEG_VENTANA     3     /* palabras tras un "no" que se invierten     */

#define PV_PRE 0                 /* la clave coincide con el inicio de palabra */
#define PV_EXA 1                 /* la clave debe ser la palabra completa      */

/* ------------------------------ ESTRUCTURAS ------------------------------ */

/* Datos de la entrevista (todos los campos del programa original) */
typedef struct {
    char nombre_estudiante[100];
    int  edad, semestre;
    char institucion[150], fecha_aplicacion[32], orientador[100];
    char modalidad;
    char admiro[3][300], admirar[3][300], diferencia[300], parecer[300];
    char canales[3][150], favorito[100], tema[150], contenido[150], cuenta[150];
    char historia[200], trama[300], personaje[300], vida[300];
    char lema[150], donde[100], explicar[200], momento[200];
    char titulo[3][100], recuerdo[3][300], sentir[3][100];
    char materia[3][75], gusta[3][150], materia_menos[3][75], menos[3][150];
    char actividades[200], distinto[150];
    char yo_soy[200], estudio_carrera[200], carrera[3][100], accion[200];
} PV_Proyecto;

/* Medicion de bienestar vocacional (se aplica antes y despues).
 * "preocupacion" mide preocupacion por la decision; NO es un indicador
 * clinico de ansiedad. */
typedef struct {
    int    r[PV_N_ESC];
    double preocupacion, claridad, confianza, exploracion, compromiso; /* 0..100 */
} PV_Chequeo;

typedef struct {
    char   alias[PV_ALIAS_MAX + 4];
    int    id_anon;               /* huella numerica del alias (0 = sin alias) */
    int    consentimiento, incluir_nombre, n_sesion;
    PV_Proyecto p;
    PV_Chequeo  pre, post;
    double riasec_dir[PV_N_RIASEC], riasec_txt[PV_N_RIASEC], riasec[PV_N_RIASEC];
    int    hay_texto;
    const char *det[PV_MAX_DET];
    int    n_det;
    double big5[PV_N_BIG5];
    int    autoeval[PV_N_COMP];
    int    interes_previo;
    double w_pers;
    int    pos, neg;
    double tono;
    int    declarada[PV_N_CARRERAS]; /* 1 si coincide con una carrera escrita */
    double afin[PV_N_CARRERAS];
    int    orden[PV_N_CARRERAS], rec[3], gusto[3], puntos;
    int    vecinos_votos[PV_N_CARRERAS], n_casos;
    int    elegida, pos_elegida;  /* pos_elegida: lugar (1..3) en la lista */
} PV_Sesion;

typedef struct {
    const char *nombre, *clave;
    double riasec[PV_N_RIASEC];   /* R I A S E C  (perfil tipico 0..1) */
    double big5[PV_N_BIG5];       /* O C E A Estabilidad               */
    int    req[PV_N_COMP];        /* nivel tipico requerido 1..5       */
    const char *situacion, *op[3];
    int    mejor;
    const char *porque;
} PV_Carrera;

typedef struct { const char *clave; int dim; int completa; } PV_Palabra;
typedef struct { const char *clave; int signo; int completa; } PV_Lexema;
typedef struct { double v[PV_N_PERFIL]; int carrera; int id; } PV_Caso;

/* ------------------------------ DATOS BASE ------------------------------ */

static const char *pv_RIASEC_N[PV_N_RIASEC] = {
    "Realista", "Investigativo", "Artistico", "Social", "Emprendedor", "Convencional"
};

static const char *pv_RIASEC_Q[PV_N_RIASEC] = {
    "Arreglar, construir o trabajar con herramientas, maquinas, plantas o animales",
    "Investigar, resolver problemas logicos o entender como funcionan las cosas",
    "Dibujar, escribir, hacer musica, dise ar o crear cosas nuevas",
    "Ayudar, ense ar, escuchar o cuidar a otras personas",
    "Liderar, vender, convencer o iniciar un negocio",
    "Organizar información, llevar cuentas, planear y seguir procedimientos"
};

static const char *pv_BIG5_N[PV_N_BIG5] = {
    "Apertura a lo nuevo", "Responsabilidad", "Extroversion", "Amabilidad",
    "Estabilidad emocional"
};

/* Dos items por rasgo; el segundo esta invertido */
static const char *pv_BIG5_Q[2 * PV_N_BIG5] = {
    "Me gusta probar ideas y experiencias nuevas",
    "Prefiero la rutina y que las cosas no cambien",
    "Cumplo mis tareas y planes",
    "Dejo todo para el ultimo momento o se me olvidan las cosas",
    "Me siento comodo(a) hablando con personas nuevas",
    "Prefiero estar callado(a) y pasar desapercibido(a)",
    "Me preocupo por los demas y los ayudo",
    "Suelo discutir o criticar a los demas",
    "Mantengo la calma cuando estoy bajo presion",
    "Me angustio o me preocupo con facilidad"
};

static const char *pv_COMP_N[PV_N_COMP] = {
    "Razonamiento analitico", "Comunicacion", "Trabajo en equipo y empatia",
    "Herramientas digitales e IA", "etica y responsabilidad"
};

static const char *pv_COMP_ACC[PV_N_COMP] = {
    "practica 20 min al dia de problemas de logica y matematicas",
    "exponen un tema de 3 minutos ante tu familia o clase y pide retroalimentacion",
    "expone a un proyecto grupal o voluntariado de tu colegio o comunidad",
    "aprende una herramienta digital y usa la IA como apoyo, verificando siempre sus respuestas",
    "analiza un dilema critico cercano y conversalo con tu orientador(a)"
};

static const char *pv_ITEMS[PV_N_ESC] = {
    "Me angustia no saber que voy a estudiar o a que me voy a dedicar",
    "Siento que me falta informacion para tomar una buena decision",
    "Tengo miedo de equivocarme en mi eleccion",
    "Siento presion de mi familia o de mi entorno para elegir",
    "Pensar en mi futuro laboral me preocupa",
    "Tengo claro hacia donde quiero ir",
    "Confio en que puedo lograr lo que me propongo",
    "He investigado varias carreras, programas u oficios",
    "He hablado con personas que trabajan en lo que me interesa",
    "Tengo claro al menos un camino que quiero seguir",
    "Me siento identificado(a) con lo que quiero estudiar o hacer"
};

/* Perfiles tipicos orientativos (juicio experto). Deben validarse con
 * datos del mercado laboral local antes de un uso institucional. */
static const PV_Carrera pv_CARR[PV_N_CARRERAS] = {
    {"Ingenieria de Sistemas y Desarrollo de Software", "sistem",
     {0.4, 0.9, 0.3, 0.1, 0.3, 0.6}, {0.8, 0.7, 0.4, 0.5, 0.6}, {5, 3, 3, 5, 4},
     "Tu programa falla y no sabes por que. La entrega es ma ana.",
     {"Cambiar cosas al azar hasta que funcione",
      "Revisar paso a paso, probar hipotesis y leer la documentacion",
      "Rendirme y esperar que alguien lo arregle"}, 1,
     "Depurar con metodo (analisis) es el dia a dia del desarrollo de software."},
    {"Ingenieria Civil, Ambiental e Industrial", "civil",
     {0.8, 0.7, 0.2, 0.2, 0.4, 0.5}, {0.6, 0.8, 0.5, 0.5, 0.6}, {5, 3, 4, 3, 4},
     "Una ladera cerca de una vereda tiene riesgo de derrumbe por las lluvias.",
     {"Esperar a ver si pasa algo",
      "Tapar la zona con tierra sin estudiarla",
      "Medir, estudiar el terreno y proponer obras de mitigacion con la comunidad"}, 2,
     "La ingenieria combina datos del terreno, normas y trabajo con la comunidad."},
    {"Medicina y Ciencias de la Salud", "medic",
     {0.3, 0.8, 0.1, 0.8, 0.2, 0.4}, {0.6, 0.8, 0.5, 0.8, 0.7}, {5, 4, 5, 3, 5},
     "Llega un paciente asustado con dolor fuerte, acompa ado de su familia.",
     {"Escuchar con calma, explicar con claridad y pedir los examenes necesarios",
      "Dar un diagnostico rapido solo para tranquilizarlos",
      "Pedirles que vuelvan otro dia"}, 0,
     "Salud exige juicio clinico, comunicacion empatica y responsabilidad."},
    {"Psicologia y Trabajo Social", "psicolog",
     {0.1, 0.6, 0.5, 0.9, 0.3, 0.2}, {0.8, 0.6, 0.6, 0.9, 0.6}, {4, 5, 5, 3, 5},
     "Un joven te cuenta que se siente sin salida.",
     {"Decirle que no es para tanto",
      "Escucharlo sin juzgar y acompa arlo a buscar apoyo profesional",
      "Darle una lista de consejos y cambiar de tema"}, 1,
     "La escucha activa y la derivacion oportuna son la base de estas profesiones."},
    {"Educacion y Etnoeducacion", "educa",
     {0.1, 0.4, 0.6, 0.9, 0.4, 0.3}, {0.7, 0.7, 0.7, 0.8, 0.6}, {3, 5, 5, 3, 5},
     "En tu clase la mitad del grupo no entiende el tema.",
     {"Repetir lo mismo con mas fuerza",
      "Seguir avanzando con quienes se entienden",
      "Explicarlo de otra forma, con ejemplos del contexto de los estudiantes"}, 2,
     "Ense ar es adaptar el mensaje al contexto de quien aprende."},
    {"Dise o, Arte y Comunicacion Audiovisual", "dise",
     {0.3, 0.3, 0.95, 0.4, 0.5, 0.1}, {0.95, 0.5, 0.6, 0.5, 0.5}, {3, 5, 4, 4, 3},
     "Un cliente rechaza tu primer dise o.",
     {"Pedir razones, tomar su retroalimentacion e iterar una nueva propuesta",
      "Defender el dise o sin escucharlo",
      "Abandonar el proyecto"}, 0,
     "Iterar con retroalimentacion es parte central del trabajo creativo."},
    {"Administracion, Mercadeo y Emprendimiento", "administr",
     {0.2, 0.3, 0.4, 0.5, 0.9, 0.6}, {0.6, 0.7, 0.8, 0.6, 0.7}, {3, 5, 4, 4, 4},
     "Tu peque o negocio vendia poco este mes.",
     {"Subir precios sin analizar",
      "Revisar datos de clientes, probar una oferta nueva y medir el resultado",
      "Cerrar de inmediato"}, 1,
     "Decidir con datos y probar hipotesis es la base del emprendimiento."},
    {"Derecho y Ciencias Politicas", "derecho",
     {0.1, 0.5, 0.3, 0.6, 0.8, 0.5}, {0.7, 0.8, 0.7, 0.5, 0.7}, {4, 5, 4, 3, 5},
     "Debes defender a una persona en un caso donde la norma es ambigua.",
     {"Improvisar en la audiencia",
      "Evitar el caso",
      "Estudiar la norma y los precedentes y construir argumentos solidos"}, 2,
     "El derecho se ejerce con analisis de normas y argumentacion rigurosa."},
    {"Agroindustria, Biologia y Ciencias Ambientales", "agro",
     {0.8, 0.8, 0.3, 0.3, 0.3, 0.3}, {0.7, 0.7, 0.4, 0.6, 0.6}, {4, 3, 4, 3, 5},
     "Un cultivo de tu regian presenta una plaga que nadie conoce.",
     {"Observar, identificar la plaga, probar un control y registrar los resultados",
      "Aplicar cualquier producto en gran cantidad",
      "Ignorarla"}, 0,
     "El metodo cientifico aplicado al campo protege cultivos y ambiente."},
    {"Contaduria, Economia y Finanzas", "contad",
     {0.1, 0.6, 0.1, 0.2, 0.6, 0.95}, {0.5, 0.9, 0.4, 0.5, 0.7}, {5, 3, 3, 4, 5},
     "Las cuentas de una microempresa no cuadran.",
     {"Ajustar un numero para que cuadre",
      "Revisar los registros uno a uno hasta hallar la diferencia",
      "Dejar que el due o se encargue"}, 1,
     "La precision y la etica son el nucleo de las finanzas."},
    {"Formacion tecnica y tecnologica (electricidad, mecanica, gastronomia, turismo)", "tecnic",
     {0.9, 0.4, 0.3, 0.4, 0.5, 0.5}, {0.6, 0.7, 0.6, 0.6, 0.6}, {3, 3, 4, 3, 4},
     "Un equipo electrico falla en el taller.",
     {"Tocar los cables para ver si hay corriente",
      "Llamar a otra persona y no aprender",
      "Desconectar, seguir el protocolo de seguridad y diagnosticar por partes"}, 2,
     "La seguridad y el diagnostico ordenado distinguen a un buen tecnico."}
};

/* Ontologia ligera: palabra clave -> dimension RIASEC (0=R ... 5=C).
 * PRE = inicio de palabra ("arregl" -> arreglar, arreglo);
 * EXA = palabra completa (evita "excelente" -> "excel").
 * Se omitieron "familia" y "amigos": aparecen en casi cualquier relato y
 * no indican por si solos un interes social. */
static const PV_Palabra pv_ONTO[] = {
    /* R - Realista */
    {"arregl", 0, PV_PRE}, {"herramient", 0, PV_PRE}, {"motor", 0, PV_PRE}, {"carro", 0, PV_PRE},
    {"campo", 0, PV_EXA}, {"finca", 0, PV_PRE}, {"cultiv", 0, PV_PRE}, {"animal", 0, PV_PRE},
    {"naturaleza", 0, PV_PRE}, {"deporte", 0, PV_PRE}, {"mecanic", 0, PV_PRE},
    {"electric", 0, PV_PRE}, {"cocin", 0, PV_PRE}, {"maquina", 0, PV_PRE}, {"plantas", 0, PV_EXA},
    {"construi", 0, PV_PRE},
    /* I - Investigativo */
    {"ciencia", 1, PV_PRE}, {"cientific", 1, PV_PRE}, {"investig", 1, PV_PRE},
    {"matematic", 1, PV_PRE}, {"fisica", 1, PV_PRE}, {"quimica", 1, PV_PRE}, {"biolog", 1, PV_PRE},
    {"experiment", 1, PV_PRE}, {"programac", 1, PV_PRE}, {"programad", 1, PV_PRE},
    {"programar", 1, PV_PRE}, {"computador", 1, PV_PRE}, {"descubr", 1, PV_PRE},
    {"analiz", 1, PV_PRE}, {"medicina", 1, PV_PRE}, {"logica", 1, PV_PRE}, {"tecnolog", 1, PV_PRE},
    /* A - Artistico */
    {"dibuj", 2, PV_PRE}, {"pint", 2, PV_PRE}, {"music", 2, PV_PRE}, {"cancion", 2, PV_PRE},
    {"escrib", 2, PV_PRE}, {"teatro", 2, PV_PRE}, {"diseno", 2, PV_PRE}, {"arte", 2, PV_EXA},
    {"artes", 2, PV_EXA}, {"artistic", 2, PV_PRE}, {"cine", 2, PV_PRE}, {"fotograf", 2, PV_PRE},
    {"creativ", 2, PV_PRE}, {"bail", 2, PV_PRE}, {"imagin", 2, PV_PRE}, {"poesia", 2, PV_PRE},
    {"novela", 2, PV_PRE},
    /* S - Social */
    {"ayud", 3, PV_PRE}, {"ensen", 3, PV_PRE}, {"cuid", 3, PV_PRE}, {"escuch", 3, PV_PRE},
    {"voluntar", 3, PV_PRE}, {"comunidad", 3, PV_PRE}, {"profesor", 3, PV_PRE},
    {"psicolog", 3, PV_PRE}, {"trabajo social", 3, PV_PRE}, {"aconsej", 3, PV_PRE},
    {"ninos", 3, PV_EXA}, {"ninas", 3, PV_EXA},
    /* E - Emprendedor */
    {"lider", 4, PV_PRE}, {"negocio", 4, PV_PRE}, {"vend", 4, PV_PRE}, {"emprend", 4, PV_PRE},
    {"dinero", 4, PV_PRE}, {"empresa", 4, PV_PRE}, {"convenc", 4, PV_PRE}, {"politic", 4, PV_PRE},
    {"debat", 4, PV_PRE}, {"competi", 4, PV_PRE}, {"influenc", 4, PV_PRE},
    /* C - Convencional */
    {"ahorr", 5, PV_PRE}, {"cuentas", 5, PV_EXA}, {"contab", 5, PV_PRE}, {"registr", 5, PV_PRE},
    {"planific", 5, PV_PRE}, {"horario", 5, PV_PRE}, {"documento", 5, PV_EXA},
    {"documentos", 5, PV_EXA}, {"archiv", 5, PV_PRE}, {"norma", 5, PV_EXA}, {"normas", 5, PV_EXA},
    {"precision", 5, PV_EXA}, {"detall", 5, PV_PRE}, {"excel", 5, PV_EXA},
    {"administr", 5, PV_PRE}, {"organiz", 5, PV_PRE}
};
#define PV_N_ONTO ((int)(sizeof(pv_ONTO) / sizeof(pv_ONTO[0])))

/* Lexico simple de tono emocional: signo +1 / -1.  Se compara contra
 * PALABRAS (no subcadenas): "inseguro" ya no cuenta como "seguro" y
 * "capaz" ya no contiene "paz". */
static const PV_Lexema pv_LEX[] = {
    {"feliz", 1, PV_PRE}, {"alegr", 1, PV_PRE}, {"contento", 1, PV_EXA}, {"contenta", 1, PV_EXA},
    {"contentos", 1, PV_EXA}, {"orgullos", 1, PV_PRE}, {"emocionad", 1, PV_PRE},
    {"amor", 1, PV_PRE}, {"divert", 1, PV_PRE}, {"tranquil", 1, PV_PRE}, {"seguro", 1, PV_EXA},
    {"segura", 1, PV_EXA}, {"motivad", 1, PV_PRE}, {"motivacion", 1, PV_EXA},
    {"agradec", 1, PV_PRE}, {"gust", 1, PV_PRE}, {"disfrut", 1, PV_PRE}, {"logr", 1, PV_PRE},
    {"paz", 1, PV_EXA}, {"esperanz", 1, PV_PRE}, {"bien", 1, PV_EXA},
    {"triste", -1, PV_PRE}, {"miedo", -1, PV_PRE}, {"temor", -1, PV_PRE}, {"asust", -1, PV_PRE},
    {"angust", -1, PV_PRE}, {"ansied", -1, PV_PRE}, {"preocup", -1, PV_PRE},
    {"verguenza", -1, PV_PRE}, {"llor", -1, PV_PRE}, {"enoj", -1, PV_PRE}, {"rabia", -1, PV_PRE},
    {"nervio", -1, PV_PRE}, {"dolor", -1, PV_PRE}, {"insegur", -1, PV_PRE}, {"culpa", -1, PV_PRE},
    {"estres", -1, PV_PRE}, {"fracas", -1, PV_PRE}, {"duda", -1, PV_PRE}, {"mal", -1, PV_EXA}
};
#define PV_N_LEX ((int)(sizeof(pv_LEX) / sizeof(pv_LEX[0])))

static const char *pv_NEGADORES[] = {"no", "nunca", "ni", "jamas", "tampoco", "sin"};
#define PV_N_NEGADORES ((int)(sizeof(pv_NEGADORES) / sizeof(pv_NEGADORES[0])))

/* ------------------------- F8: ENTRADA SEGURA ------------------------- */

enum { PV_LEER_EOF = 0, PV_LEER_OK = 1, PV_LEER_RECORTADO = 2 };

/* Lee una linea de forma segura. Quita \r y \n, descarta el sobrante y
 * avisa si la respuesta fue mas larga que el buffer. */
static int pv_leer(char *dst, size_t n) {
    char *nl;
    int c;

    if (!fgets(dst, (int)n, stdin)) {
        dst[0] = '\0';
        return PV_LEER_EOF;
    }
    nl = strpbrk(dst, "\r\n");
    if (nl) {
        *nl = '\0';
        return PV_LEER_OK;
    }
    /* Sin salto de linea: la linea llena el buffer. Si lo siguiente es el
     * fin de la linea, no se perdio nada; si no, se recorta. */
    c = getchar();
    if (c == '\n' || c == EOF) return PV_LEER_OK;
    while (c != '\n' && c != EOF) c = getchar();
    return PV_LEER_RECORTADO;
}

static void pv_preg(const char *prompt, char *dst, size_t n) {
    printf("%s", prompt);
    if (pv_leer(dst, n) == PV_LEER_RECORTADO) {
        printf("   (Tu respuesta era muy larga y se recorta a %d caracteres.)\n", (int)(n - 1));
    }
}

/* Pregunta con rotulo numerado: "Persona 2: " */
static void pv_preg_num(const char *rotulo, int k, char *dst, size_t n) {
    char etiqueta[64];
    snprintf(etiqueta, sizeof etiqueta, "%s %d: ", rotulo, k);
    pv_preg(etiqueta, dst, n);
}

/* El tamano siempre sale de la declaracion del campo (sizeof), nunca de un literal */
#define PV_PREG(prompt, campo)       pv_preg((prompt), (campo), sizeof(campo))
#define PV_PREG_N(rotulo, k, campo)  pv_preg_num((rotulo), (k), (campo), sizeof(campo))

/* Pide un entero y repite hasta que sea valido. Con strtol se rechaza
 * "3abc"; ante fin de entrada devuelve min para no quedar en un ciclo. */
static int pv_leer_entero(const char *prompt, int min, int max) {
    char b[32];
    char *fin;
    long v;

    for (;;) {
        printf("%s", prompt);
        if (pv_leer(b, sizeof b) == PV_LEER_EOF) return min;
        errno = 0;
        v = strtol(b, &fin, 10);
        while (*fin == ' ' || *fin == '\t') fin++;
        if (fin != b && *fin == '\0' && errno == 0 && v >= min && v <= max) {
            return (int)v;
        }
        printf("   Escribe un numero entre %d y %d.\n", min, max);
    }
}

/* ------------------------------ UTILIDADES ------------------------------ */

/* Raiz cuadrada por Newton-Raphson: evita depender de math.h y de -lm */
static double pv_raiz(double x) {
    double g;
    int i;

    if (x <= 0) return 0;
    g = x > 1 ? x / 2 : 1;
    for (i = 0; i < 30; i++) g = 0.5 * (g + x / g);
    return g;
}

static double pv_absd(double x) { return x < 0 ? -x : x; }

static double pv_dist(const double *a, const double *b, int n) {
    double s = 0, d;
    int i;

    for (i = 0; i < n; i++) {
        d = a[i] - b[i];
        s += d * d;
    }
    return pv_raiz(s);
}

/* Unico criterio de redondeo del programa (mitad hacia afuera de cero) */
static int pv_redondear(double v) { return (int)(v + (v >= 0 ? 0.5 : -0.5)); }

/* Porcentaje exacto: para archivos y calculos */
static int pv_pct(double v) { return pv_redondear(v * 100.0); }

/* Porcentaje para mostrar: de 5 en 5, para no sugerir precision falsa */
static int pv_pct_aprox(double v) { return 5 * pv_redondear(v * 20.0); }

/* Barra de 5 niveles (los instrumentos son breves; mas niveles enganan) */
static void pv_barra(FILE *f, double v) {
    int n = pv_redondear(v * 5.0);
    int i;

    fputc('[', f);
    for (i = 0; i < 5; i++) fputc(i < n ? '#' : '.', f);
    fputc(']', f);
}

/* Letras acentuadas (Latin-1) -> letra simple */
static char pv_sin_acento(unsigned char l1) {
    switch (l1) {
    case 0xE1: case 0xC1: return 'a';
    case 0xE9: case 0xC9: return 'e';
    case 0xED: case 0xCD: return 'i';
    case 0xF3: case 0xD3: return 'o';
    case 0xFA: case 0xDA: case 0xFC: case 0xDC: return 'u';
    case 0xF1: case 0xD1: return 'n';
    }
    return ' ';
}

/* Devuelve la letra base (minuscula, sin tilde) del caracter en s[*i], o
 * ' ' si no es letra ni digito. Avanza *i si el caracter es UTF-8 de 2 bytes.
 * Truco UTF-8: una letra latina acentuada es el byte 0xC3 seguido de un
 * byte b; sumando 0x40 a b se obtiene su codigo Latin-1 (p. ej. 0xA1 + 0x40
 * = 0xE1 = 'a' con tilde). */
static char pv_letra_base(const char *s, size_t *i) {
    unsigned char c = (unsigned char)s[*i];

    if (c == 0xC3 && s[*i + 1] != '\0') {
        (*i)++;
        return pv_sin_acento((unsigned char)((unsigned char)s[*i] + 0x40));
    }
    if (c >= 128) return pv_sin_acento(c);
    if (c >= 'A' && c <= 'Z') return (char)(c + 32);
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return (char)c;
    return ' ';
}

/* Minusculas, sin acentos ni signos, espacios simples, con un espacio al
 * inicio y otro al final (para buscar palabras con " palabra ") */
static void pv_normalizar(const char *src, char *dst, size_t n) {
    size_t i, j = 0;
    char c;

    if (n < 3) {
        if (n > 0) dst[0] = '\0';
        return;
    }
    dst[j++] = ' ';
    for (i = 0; src[i] && j + 2 < n; i++) {
        c = pv_letra_base(src, &i);
        if (c == ' ' && dst[j - 1] == ' ') continue;
        dst[j++] = c;
    }
    if (dst[j - 1] != ' ') dst[j++] = ' ';
    dst[j] = '\0';
}

/* 1 si "palabra" coincide con la clave (inicio de palabra o completa) */
static int pv_coincide_palabra(const char *palabra, const char *clave, int completa) {
    if (completa) return strcmp(palabra, clave) == 0;
    return strncmp(palabra, clave, strlen(clave)) == 0;
}

/* 1 si el texto normalizado contiene la clave como palabra (o frase) */
static int pv_contiene_palabra(const char *norm, const char *clave, int completa) {
    char patron[64];

    if (completa) snprintf(patron, sizeof patron, " %s ", clave);
    else          snprintf(patron, sizeof patron, " %s", clave);
    return strstr(norm, patron) != NULL;
}

/* Agrega s a buf (con separador) sin desbordar */
static void pv_agregar(char *buf, size_t n, const char *s) {
    size_t l = strlen(buf);

    if (l + 4 >= n) return;
    strncat(buf, s, n - l - 4);
    strcat(buf, " . ");
}

static void pv_limpiar_alias(char *a) {
    char t[PV_ALIAS_MAX + 1];
    size_t i, j = 0;
    char c;

    for (i = 0; a[i] && j < PV_ALIAS_MAX; i++) {
        c = pv_letra_base(a, &i);
        if (c != ' ') t[j++] = c;
    }
    t[j] = '\0';
    strcpy(a, j ? t : "anonimo");
}

/* Huella numerica del alias: permite separar los casos de cada estudiante
 * sin guardar el alias en el archivo de casos */
static int pv_hash_alias(const char *a) {
    unsigned long h = 5381UL;

    while (*a) h = (h * 33UL + (unsigned char)*a++) % 1000000007UL;
    return (int)h;
}

static void pv_copiar_sin_comas(char *dst, size_t n, const char *src) {
    size_t i;

    for (i = 0; src[i] && i + 1 < n; i++) dst[i] = (src[i] == ',') ? ' ' : src[i];
    dst[i] = '\0';
}

static void pv_fecha_hoy(char *dst, size_t n) {
    time_t t = time(NULL);
    struct tm *tm_local = localtime(&t);

    if (!tm_local || strftime(dst, n, "%Y-%m-%d", tm_local) == 0) {
        snprintf(dst, n, "sin-fecha");
    }
}

static int pv_existe_archivo(const char *nombre) {
    FILE *f = fopen(nombre, "r");

    if (!f) return 0;
    fclose(f);
    return 1;
}

/* Cierra el archivo y dice si TODO se escribio bien */
static int pv_cerrar_ok(FILE *f) {
    int ok = !ferror(f);

    if (fclose(f) != 0) ok = 0;
    return ok;
}

/* Divide una linea CSV en el mismo buffer. Conserva los campos vacios
 * (por eso una fecha vacia ya no hace perder la linea). */
static int pv_dividir_csv(char *linea, char *campos[], int max) {
    int n = 0;
    char *p = linea;
    char *fin = strpbrk(linea, "\r\n");

    if (fin) *fin = '\0';
    campos[n++] = p;
    while (*p && n < max) {
        if (*p == ',') {
            *p = '\0';
            campos[n++] = p + 1;
        }
        p++;
    }
    return n;
}

static int pv_entero_csv(const char *s, int *out) {
    char *fin;
    long v;

    if (*s == '\0') return 0;
    errno = 0;
    v = strtol(s, &fin, 10);
    if (*fin != '\0' || errno != 0 || v < INT_MIN || v > INT_MAX) return 0;
    *out = (int)v;
    return 1;
}

static int pv_dominante(const double *v, int n) {
    int m = 0, i;

    for (i = 1; i < n; i++) {
        if (v[i] > v[m]) m = i;
    }
    return m;
}

/* Llena idx con los indices de v ordenados de mayor a menor (insercion) */
static void pv_ordenar_desc(const double *v, int *idx, int n) {
    int i, j, x;

    for (i = 0; i < n; i++) idx[i] = i;
    for (i = 1; i < n; i++) {
        x = idx[i];
        j = i - 1;
        while (j >= 0 && v[idx[j]] < v[x]) {
            idx[j + 1] = idx[j];
            j--;
        }
        idx[j + 1] = x;
    }
}

/* ------------------------- F3: MEDICION PRE / POST ------------------------- */

static void pv_calcular_indices(PV_Chequeo *c) {
    int s = c->r[0] + c->r[1] + c->r[2] + c->r[3] + c->r[4];

    c->preocupacion = (s - 5) / 20.0 * 100.0;
    c->claridad     = (c->r[5] - 1) / 4.0 * 100.0;
    c->confianza    = (c->r[6] - 1) / 4.0 * 100.0;
    c->exploracion  = (c->r[7] + c->r[8] - 2) / 8.0 * 100.0;
    c->compromiso   = (c->r[9] + c->r[10] - 2) / 8.0 * 100.0;
}

static void pv_aplicar_chequeo(PV_Chequeo *c, const char *titulo) {
    int i;

    printf("\n--- %s ---\n", titulo);
    printf("Responde de 1 (nada de acuerdo) a 5 (totalmente de acuerdo).\n");
    for (i = 0; i < PV_N_ESC; i++) {
        printf("%2d/%d) %s\n", i + 1, PV_N_ESC, pv_ITEMS[i]);
        c->r[i] = pv_leer_entero("      Tu respuesta (1-5): ", 1, 5);
    }
    pv_calcular_indices(c);
}

/* Cortes por terciles de la escala 0..100; son orientativos, no clinicos */
static const char *pv_nivel_preocupacion(double a) {
    if (a < PV_CORTE_MEDIO) return "baja";
    if (a < PV_CORTE_ALTO) return "moderada";
    return "alta";
}

/* Un cambio menor que UMBRAL_CAMBIO puntos no se presenta como mejora */
static void pv_linea_cambio(FILE *f, const char *nombre, double pre, double post,
                         int menos_es_mejor) {
    double d = post - pre;
    const char *txt;

    if (pv_absd(d) < PV_UMBRAL_CAMBIO) txt = "sin cambio relevante";
    else if (menos_es_mejor ? d < 0 : d > 0) txt = "mejoras";
    else txt = "empeoras";
    fprintf(f, "   %-30s %3d -> %3d  (%+d)  %s\n",
            nombre, pv_redondear(pre), pv_redondear(post), pv_redondear(d), txt);
}

/* ------------------- F2: SEGUIMIENTO LONGITUDINAL (archivo) ------------------- */

static void pv_ruta(char *dst, size_t n, const char *pref, const char *alias, const char *ext) {
    snprintf(dst, n, "%s_%s.%s", pref, alias, ext);
}

static void pv_cargar_historial(PV_Sesion *s) {
    char nombre[PV_RUTA_MAX], linea[256];
    char *c[10];
    int v[7], n = 0, k, ok;
    FILE *f;

    pv_ruta(nombre, sizeof nombre, "seguimiento", s->alias, "csv");
    s->n_sesion = 1;
    f = fopen(nombre, "r");
    if (!f) {
        printf("Primera sesion registrada para el codigo '%s'.\n", s->alias);
        return;
    }
    printf("\nHistorial de tus sesiones anteriores (codigo '%s'):\n", s->alias);
    printf("   Fecha            Preocupacion(pre->post)  Claridad  Confianza  Explor.  Compromiso\n");
    while (fgets(linea, sizeof linea, f)) {
        if (pv_dividir_csv(linea, c, 9) != 8) continue;
        ok = 1;
        for (k = 1; k < 8; k++) {
            if (!pv_entero_csv(c[k], &v[k - 1])) ok = 0;
        }
        if (!ok) continue;
        printf("   %-16s %4d -> %-4d             %5d     %5d     %5d     %5d\n",
               c[0][0] ? c[0] : "(sin fecha)", v[0], v[1], v[2], v[3], v[4], v[5]);
        n++;
    }
    fclose(f);
    s->n_sesion = n + 1;
    printf("Esta sera tu sesion %d. (El estudio de Pordelan et al. usar %d sesiones; "
           "el seguimiento en el tiempo sostiene los efectos.)\n",
           s->n_sesion, PV_N_SESIONES_REC);
}

static int pv_guardar_seguimiento(const PV_Sesion *s) {
    char nombre[PV_RUTA_MAX], fecha[32];
    FILE *f;

    pv_ruta(nombre, sizeof nombre, "seguimiento", s->alias, "csv");
    f = fopen(nombre, "a");
    if (!f) return 0;
    pv_copiar_sin_comas(fecha, sizeof fecha, s->p.fecha_aplicacion);
    fprintf(f, "%s,%d,%d,%d,%d,%d,%d,%d\n", fecha,
            pv_redondear(s->pre.preocupacion), pv_redondear(s->post.preocupacion),
            pv_redondear(s->post.claridad), pv_redondear(s->post.confianza),
            pv_redondear(s->post.exploracion), pv_redondear(s->post.compromiso),
            s->elegida);
    return pv_cerrar_ok(f);
}

/* Evidencia anonima pre/post: permite medir el efecto real de la herramienta.
 * Los nombres de columna "ans_*" se conservan por compatibilidad con los
 * archivos ya generados; miden preocupacion por la decision. */
static int pv_guardar_evidencia(const PV_Sesion *s) {
    int nuevo = !pv_existe_archivo(PV_ARCH_EVID);
    FILE *f = fopen(PV_ARCH_EVID, "a");

    if (!f) return 0;
    if (nuevo) {
        fprintf(f, "edad,semestre,modalidad,ans_pre,ans_post,clar_pre,clar_post,"
                   "conf_pre,conf_post,expl_pre,expl_post,comp_pre,comp_post,"
                   "interes_previo,sesion\n");
    }
    fprintf(f, "%d,%d,%c,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
            s->p.edad, s->p.semestre, s->p.modalidad,
            pv_redondear(s->pre.preocupacion), pv_redondear(s->post.preocupacion),
            pv_redondear(s->pre.claridad), pv_redondear(s->post.claridad),
            pv_redondear(s->pre.confianza), pv_redondear(s->post.confianza),
            pv_redondear(s->pre.exploracion), pv_redondear(s->post.exploracion),
            pv_redondear(s->pre.compromiso), pv_redondear(s->post.compromiso),
            s->interes_previo, s->n_sesion);
    return pv_cerrar_ok(f);
}

/* Caso anonimo: 6 RIASEC + 5 Big Five (0..100), area elegida, huella del
 * alias y posicion (1..3) que ocupaba el area elegida en la lista. */
static int pv_guardar_caso(const PV_Sesion *s) {
    FILE *f = fopen(PV_ARCH_CASOS, "a");
    int i;

    if (!f) return 0;
    for (i = 0; i < PV_N_RIASEC; i++) fprintf(f, "%d,", pv_pct(s->riasec[i]));
    for (i = 0; i < PV_N_BIG5; i++) fprintf(f, "%d,", pv_pct(s->big5[i]));
    fprintf(f, "%d,%d,%d\n", s->elegida, s->id_anon, s->pos_elegida);
    return pv_cerrar_ok(f);
}

/* ------------------------- F4: ONTOLOGIA LIGERA (texto) ------------------------- */

static void pv_analizar_texto_riasec(PV_Sesion *s) {
    static char raw[PV_RAW_MAX], norm[PV_RAW_MAX + 8];
    const PV_Proyecto *p = &s->p;
    int cnt[PV_N_RIASEC] = {0};
    int i, d;
    double v;

    raw[0] = '\0';
    for (i = 0; i < 3; i++) {
        pv_agregar(raw, sizeof raw, p->admiro[i]);
        pv_agregar(raw, sizeof raw, p->admirar[i]);
        pv_agregar(raw, sizeof raw, p->canales[i]);
        pv_agregar(raw, sizeof raw, p->materia[i]);
        pv_agregar(raw, sizeof raw, p->gusta[i]);
        pv_agregar(raw, sizeof raw, p->carrera[i]);
    }
    pv_agregar(raw, sizeof raw, p->parecer);
    pv_agregar(raw, sizeof raw, p->favorito);
    pv_agregar(raw, sizeof raw, p->tema);
    pv_agregar(raw, sizeof raw, p->cuenta);
    pv_agregar(raw, sizeof raw, p->historia);
    pv_agregar(raw, sizeof raw, p->trama);
    pv_agregar(raw, sizeof raw, p->vida);
    pv_agregar(raw, sizeof raw, p->actividades);
    pv_agregar(raw, sizeof raw, p->distinto);
    pv_agregar(raw, sizeof raw, p->yo_soy);
    pv_agregar(raw, sizeof raw, p->estudio_carrera);
    pv_normalizar(raw, norm, sizeof norm);

    /* Cada clave distinta cuenta una vez: repetir una palabra no infla el tipo */
    s->n_det = 0;
    for (i = 0; i < PV_N_ONTO; i++) {
        if (!pv_contiene_palabra(norm, pv_ONTO[i].clave, pv_ONTO[i].completa)) continue;
        cnt[pv_ONTO[i].dim]++;
        if (s->n_det < PV_MAX_DET) s->det[s->n_det++] = pv_ONTO[i].clave;
    }

    /* Escala ABSOLUTA: TXT_SAT palabras distintas = 100% del texto */
    s->hay_texto = 0;
    for (d = 0; d < PV_N_RIASEC; d++) {
        v = (double)cnt[d] / PV_TXT_SAT;
        s->riasec_txt[d] = v > 1.0 ? 1.0 : v;
        if (cnt[d] > 0) s->hay_texto = 1;
    }
}

/* Une test directo y texto. Ambos estan en escala absoluta 0..1, igual que
 * los perfiles de las carreras (v2.0 dividia por el maximo y convertia un
 * perfil plano en 100% en los seis tipos). */
static void pv_combinar_riasec(PV_Sesion *s) {
    int d;

    for (d = 0; d < PV_N_RIASEC; d++) {
        if (s->hay_texto) {
            s->riasec[d] = PV_PESO_TEST * s->riasec_dir[d] + PV_PESO_TEXTO * s->riasec_txt[d];
        } else {
            s->riasec[d] = s->riasec_dir[d];
        }
    }
}

/* El orden relativo se muestra solo como texto, no como porcentaje */
static void pv_texto_interes_mas_alto(FILE *f, const PV_Sesion *s) {
    int idx[PV_N_RIASEC], d;
    double mx = s->riasec[0], mn = s->riasec[0];

    for (d = 1; d < PV_N_RIASEC; d++) {
        if (s->riasec[d] > mx) mx = s->riasec[d];
        if (s->riasec[d] < mn) mn = s->riasec[d];
    }
    if (mx < 0.25) {
        fprintf(f, "   En general marcaste poco interes en estas actividades.\n");
        return;
    }
    if (mx - mn < PV_PLANO_RIASEC) {
        fprintf(f, "   Tus respuestas fueron parejas: ningun tipo destaca mucho sobre los demas.\n");
        return;
    }
    pv_ordenar_desc(s->riasec, idx, PV_N_RIASEC);
    fprintf(f, "   Tus intereses mas altos son: %s y %s.\n",
            pv_RIASEC_N[idx[0]], pv_RIASEC_N[idx[1]]);
}

/* ------------------------- F12: TONO EMOCIONAL ------------------------- */

static int pv_es_negador(const char *w) {
    int i;

    for (i = 0; i < PV_N_NEGADORES; i++) {
        if (strcmp(w, pv_NEGADORES[i]) == 0) return 1;
    }
    return 0;
}

static int pv_signo_palabra(const char *w) {
    int i;

    for (i = 0; i < PV_N_LEX; i++) {
        if (pv_coincide_palabra(w, pv_LEX[i].clave, pv_LEX[i].completa)) return pv_LEX[i].signo;
    }
    return 0;
}

/* Recorre las palabras una a una. Una palabra con carga emocional que
 * aparece hasta NEG_VENTANA palabras despues de un negador ("no me siento
 * seguro") invierte su signo. Limitacion: la puntuacion se elimina, asi que
 * la negacion puede cruzar de una frase a la siguiente. */
static void pv_analizar_emocion(PV_Sesion *s) {
    static char raw[PV_EMO_MAX], norm[PV_EMO_MAX + 8];
    const PV_Proyecto *p = &s->p;
    char w[32];
    const char *q;
    size_t len;
    int i, desde_neg = 99, sg;

    raw[0] = '\0';
    for (i = 0; i < 3; i++) {
        pv_agregar(raw, sizeof raw, p->recuerdo[i]);
        pv_agregar(raw, sizeof raw, p->sentir[i]);
    }
    pv_agregar(raw, sizeof raw, p->vida);
    pv_agregar(raw, sizeof raw, p->momento);
    pv_agregar(raw, sizeof raw, p->diferencia);
    pv_agregar(raw, sizeof raw, p->explicar);
    pv_normalizar(raw, norm, sizeof norm);

    s->pos = s->neg = 0;
    q = norm;
    while (*q) {
        while (*q == ' ') q++;
        if (!*q) break;
        len = 0;
        while (*q && *q != ' ') {
            if (len + 1 < sizeof w) w[len++] = *q;
            q++;
        }
        w[len] = '\0';
        if (pv_es_negador(w)) {
            desde_neg = 0;
            continue;
        }
        if (desde_neg < 99) desde_neg++;
        sg = pv_signo_palabra(w);
        if (sg != 0 && desde_neg <= PV_NEG_VENTANA) sg = -sg;
        if (sg > 0) s->pos++;
        else if (sg < 0) s->neg++;
    }
    s->tono = (s->pos + s->neg) ? (double)(s->pos - s->neg) / (s->pos + s->neg) : 0.0;
}

static const char *pv_mensaje_tono(double t) {
    if (t >= PV_TONO_UMBRAL) {
        return "Tus relatos tienen un tono mayormente positivo. Aprovecha esa energia para explorar.";
    }
    if (t <= -PV_TONO_UMBRAL) {
        return "En tus relatos aparecen emociones dificiles. Es normal; conversa tus resultados "
               "con tu orientador(a) o alguien de confianza.";
    }
    return "Tus relatos muestran un tono mixto o neutro. Ve a tu ritmo.";
}

/* ------------------------- F6: RECOMENDADOR HIBRIDO ------------------------- */

/* Marca las carreras que el estudiante escribio; se calcula UNA vez */
static void pv_calcular_declaradas(PV_Sesion *s) {
    char norm[3][128];
    int i, c;

    for (i = 0; i < 3; i++) pv_normalizar(s->p.carrera[i], norm[i], sizeof norm[i]);
    for (c = 0; c < PV_N_CARRERAS; c++) {
        s->declarada[c] = 0;
        for (i = 0; i < 3; i++) {
            if (pv_contiene_palabra(norm[i], pv_CARR[c].clave, 0)) s->declarada[c] = 1;
        }
    }
}

/* Lee los casos anonimos previos (formato de 14 campos). Conserva los
 * MAX_CASOS mas recientes. Las lineas del formato anterior (12 campos)
 * se ignoran: guardaban el RIASEC en otra escala. */
static int pv_cargar_casos(PV_Caso *casos, int max) {
    char linea[256];
    char *c[16];
    int total = 0, i, v, ok;
    PV_Caso tmp;
    FILE *f = fopen(PV_ARCH_CASOS, "r");

    if (!f) return 0;
    while (fgets(linea, sizeof linea, f)) {
        if (pv_dividir_csv(linea, c, 15) != 14) continue;
        ok = 1;
        for (i = 0; i < PV_N_PERFIL && ok; i++) {
            ok = pv_entero_csv(c[i], &v) && v >= 0 && v <= 100;
            if (ok) tmp.v[i] = v / 100.0;
        }
        if (ok) {
            ok = pv_entero_csv(c[PV_N_PERFIL], &tmp.carrera)
                 && tmp.carrera >= 0 && tmp.carrera < PV_N_CARRERAS;
        }
        if (ok) ok = pv_entero_csv(c[PV_N_PERFIL + 1], &tmp.id);
        if (ok) {
            /* Se guarda al final: un renglón dañado ya no pisa un caso válido */
            casos[total % max] = tmp;
            total++;
        }
    }
    fclose(f);
    return total < max ? total : max;
}

/* k vecinos mas cercanos. No se cuentan los casos del propio estudiante
 * (mismo alias) y cada alias vota una sola vez. */
static void pv_knn_votos(PV_Sesion *s, const PV_Caso *casos, int n) {
    double u[PV_N_PERFIL], d, md;
    int usado[PV_MAX_CASOS] = {0};
    int ids[PV_K_VECINOS];
    int i, j, k, mejor, repetido;

    for (i = 0; i < PV_N_RIASEC; i++) u[i] = s->riasec[i];
    for (i = 0; i < PV_N_BIG5; i++) u[PV_N_RIASEC + i] = s->big5[i];
    for (k = 0; k < PV_K_VECINOS; k++) {
        mejor = -1;
        md = 1e9;
        for (i = 0; i < n; i++) {
            if (usado[i]) continue;
            if (s->id_anon != 0 && casos[i].id == s->id_anon) continue;
            repetido = 0;
            for (j = 0; j < k; j++) {
                if (casos[i].id != 0 && casos[i].id == ids[j]) repetido = 1;
            }
            if (repetido) continue;
            d = pv_dist(u, casos[i].v, PV_N_PERFIL);
            if (d < md) {
                md = d;
                mejor = i;
            }
        }
        if (mejor < 0) break;
        usado[mejor] = 1;
        ids[k] = casos[mejor].id;
        s->vecinos_votos[casos[mejor].carrera]++;
    }
}

/* Razonamiento por casos entre estudiantes anteriores (anonimos) */
static void pv_razonar_por_casos(PV_Sesion *s) {
    static PV_Caso casos[PV_MAX_CASOS];

    memset(s->vecinos_votos, 0, sizeof s->vecinos_votos);
    s->n_casos = pv_cargar_casos(casos, PV_MAX_CASOS);
    if (s->n_casos < PV_K_VECINOS) return; /* arranque en frio: perfiles tipicos + test */
    pv_knn_votos(s, casos, s->n_casos);
}

static void pv_calcular_afinidades(PV_Sesion *s) {
    double sr, sb, a;
    int c;

    pv_calcular_declaradas(s);
    for (c = 0; c < PV_N_CARRERAS; c++) {
        sr = 1.0 - pv_dist(s->riasec, pv_CARR[c].riasec, PV_N_RIASEC) / pv_raiz(PV_N_RIASEC);
        sb = 1.0 - pv_dist(s->big5, pv_CARR[c].big5, PV_N_BIG5) / pv_raiz(PV_N_BIG5);
        a = (1.0 - s->w_pers) * sr + s->w_pers * sb;
        if (s->declarada[c]) a += PV_BONO_DECLARADA;
        a += PV_BONO_VECINO * s->vecinos_votos[c];
        s->afin[c] = a < 0 ? 0 : (a > 1 ? 1 : a);
    }
    pv_ordenar_desc(s->afin, s->orden, PV_N_CARRERAS);
}

static int pv_ya_elegida(const PV_Sesion *s, int n, int c) {
    int j;

    for (j = 0; j < n; j++) {
        if (s->rec[j] == c) return 1;
    }
    return 0;
}

/* F9: sin interes previo se muestran areas diversas para explorar;
 * con interes previo, las 3 mejores */
static void pv_elegir_recomendaciones(PV_Sesion *s) {
    int n = 0, i, j, c, dup;

    s->rec[n++] = s->orden[0];
    if (s->interes_previo) {
        s->rec[1] = s->orden[1];
        s->rec[2] = s->orden[2];
        return;
    }
    /* Primero, areas con distinto tipo RIASEC dominante */
    for (i = 1; i < PV_N_CARRERAS && n < 3; i++) {
        c = s->orden[i];
        dup = 0;
        for (j = 0; j < n; j++) {
            if (pv_dominante(pv_CARR[c].riasec, PV_N_RIASEC) == pv_dominante(pv_CARR[s->rec[j]].riasec, PV_N_RIASEC)) {
                dup = 1;
            }
        }
        if (!dup) s->rec[n++] = c;
    }
    /* Si faltan, se completan con las siguientes mejores */
    for (i = 1; i < PV_N_CARRERAS && n < 3; i++) {
        c = s->orden[i];
        if (!pv_ya_elegida(s, n, c)) s->rec[n++] = c;
    }
}

/* ------------------------- F7: EXPLICABILIDAD ------------------------- */

static void pv_explicar_carrera(FILE *f, const PV_Sesion *s, int c) {
    const PV_Carrera *k = &pv_CARR[c];
    int idx[PV_N_RIASEC], big[PV_N_BIG5], d, dim = 0, es_riasec = 1;
    double con[PV_N_RIASEC], cer[PV_N_BIG5], x, mayor = -1.0;

    for (d = 0; d < PV_N_RIASEC; d++) con[d] = s->riasec[d] * k->riasec[d];
    for (d = 0; d < PV_N_BIG5; d++) cer[d] = 1.0 - pv_absd(s->big5[d] - k->big5[d]);
    pv_ordenar_desc(con, idx, PV_N_RIASEC);
    pv_ordenar_desc(cer, big, PV_N_BIG5);

    fprintf(f, "   Por que te la sugiero:\n");
    fprintf(f, "    + Intereses: %s (tu %d%%, perfil tipico %d%%) y %s (tu %d%%, perfil %d%%).\n",
            pv_RIASEC_N[idx[0]], pv_pct_aprox(s->riasec[idx[0]]), pv_pct_aprox(k->riasec[idx[0]]),
            pv_RIASEC_N[idx[1]], pv_pct_aprox(s->riasec[idx[1]]), pv_pct_aprox(k->riasec[idx[1]]));
    fprintf(f, "    + Personalidad: te pareces mas al perfil tipico en %s y en %s.\n",
            pv_BIG5_N[big[0]], pv_BIG5_N[big[1]]);

    /* Mayor diferencia (lo que menos encaja) */
    for (d = 0; d < PV_N_RIASEC; d++) {
        x = pv_absd(s->riasec[d] - k->riasec[d]);
        if (x > mayor) { mayor = x; dim = d; es_riasec = 1; }
    }
    for (d = 0; d < PV_N_BIG5; d++) {
        x = pv_absd(s->big5[d] - k->big5[d]);
        if (x > mayor) { mayor = x; dim = d; es_riasec = 0; }
    }
    if (es_riasec) {
        fprintf(f, "    - Donde menos encajas: %s (tu %d%% vs perfil %d%%).\n",
                pv_RIASEC_N[dim], pv_pct_aprox(s->riasec[dim]), pv_pct_aprox(k->riasec[dim]));
    } else {
        fprintf(f, "    - Donde menos encajas: %s (tu %d%% vs perfil %d%%).\n",
                pv_BIG5_N[dim], pv_pct_aprox(s->big5[dim]), pv_pct_aprox(k->big5[dim]));
    }
    if (s->declarada[c]) {
        fprintf(f, "    + Coincide con una opcion que tu mismo(a) escribiste.\n");
    }
    if (s->vecinos_votos[c] > 0) {
        fprintf(f, "    + %d estudiante(s) de perfil parecido eligieron explorar esta area.\n",
                s->vecinos_votos[c]);
    }
}

/* ------------------------- F11: BRECHA DE COMPETENCIAS ------------------------- */

static void pv_brechas_carrera(FILE *f, const PV_Sesion *s, int c) {
    int hay = 0, j, g;

    fprintf(f, "   Competencias a fortalecer:\n");
    for (j = 0; j < PV_N_COMP; j++) {
        g = pv_CARR[c].req[j] - s->autoeval[j];
        if (g >= 1) {
            hay = 1;
            fprintf(f, "    - %s: tienes %d, el perfil tipico pide ~%d. Accion: %s.\n",
                    pv_COMP_N[j], s->autoeval[j], pv_CARR[c].req[j], pv_COMP_ACC[j]);
        }
    }
    if (!hay) {
        fprintf(f, "    - Alcanzas o superas el nivel tipico en las 5 competencias. "
                   "Sigue profundizando.\n");
    }
}

/* ------------------------- F10: SIMULACION Y PUNTOS ------------------------- */

static void pv_mostrar_situacion(const PV_Carrera *c, int k) {
    int j;

    printf("\n[ Simulacion %d/3: un dia como estudiante/profesional de %s ]\n", k + 1, c->nombre);
    printf("Situacion: %s\n", c->situacion);
    for (j = 0; j < 3; j++) printf("  %d) %s\n", j + 1, c->op[j]);
}

/* Puntuacion pura: no imprime ni lee */
static int pv_puntos_por_respuesta(const PV_Carrera *c, int r) {
    return r == c->mejor ? PV_PTS_ACIERTO : PV_PTS_PARTICIPA;
}

static void pv_simular(PV_Sesion *s, int k) {
    const PV_Carrera *c = &pv_CARR[s->rec[k]];
    int r, pts;

    pv_mostrar_situacion(c, k);
    r = pv_leer_entero(" a quien aras? (1-3): ", 1, 3) - 1;
    pts = pv_puntos_por_respuesta(c, r);
    s->puntos += pts;
    if (r == c->mejor) {
        printf("  +%d puntos. %s\n", pts, c->porque);
    } else {
        printf("  +%d puntos por participar. Una opcion mas salida era la %d. %s\n",
               pts, c->mejor + 1, c->porque);
    }
    s->gusto[k] = pv_leer_entero(" que tanto disfrutaste imaginar esta situacion? "
                              "(1 nada - 5 muchisimo): ", 1, 5);
}

static const char *pv_nivel_puntos(int p) {
    if (p < 15) return "Explorador(a) en inicio";
    if (p < 30) return "Explorador(a)";
    return "Navegante vocacional";
}

/* Reordena las 3 recomendaciones segun lo que el estudiante disfruto */
static void pv_reordenar_por_gusto(PV_Sesion *s) {
    double a[3];
    int o[3], rec[3], gusto[3], i;

    for (i = 0; i < 3; i++) {
        a[i] = s->afin[s->rec[i]] + PV_AJUSTE_GUSTO * ((s->gusto[i] - 3) / 2.0);
    }
    pv_ordenar_desc(a, o, 3);
    for (i = 0; i < 3; i++) {
        rec[i] = s->rec[o[i]];
        gusto[i] = s->gusto[o[i]];
    }
    for (i = 0; i < 3; i++) {
        s->rec[i] = rec[i];
        s->gusto[i] = gusto[i];
    }
}

/* ------------------------- RESUMEN (original ampliado) ------------------------- */

static void pv_resumen_datos(FILE *f, const PV_Sesion *s, int mostrar_nombre) {
    const PV_Proyecto *p = &s->p;

    fprintf(f, "------- DATOS GENERALES -------\n");
    fprintf(f, "NOMBRE DEL ESTUDIANTE: %s\n", mostrar_nombre ? p->nombre_estudiante : "(omitido en el archivo)");
    fprintf(f, "EDAD: %d\n", p->edad);
    fprintf(f, "GRADO/SEMESTRE: %d\n", p->semestre);
    fprintf(f, "INSTITUCION EDUCATIVA: %s\n", p->institucion);
    fprintf(f, "FECHA: %s\n", p->fecha_aplicacion);
    fprintf(f, "ORIENTADOR: %s\n", p->orientador);
    fprintf(f, "MODALIDAD: %c\n", p->modalidad);
    fprintf(f, "SESION NUMERO: %d\n", s->n_sesion);
}

static void pv_resumen_narrativa(FILE *f, const PV_Proyecto *p) {
    int i;

    fprintf(f, "\n------- MODELOS A SEGUIR -------\n");
    for (i = 0; i < 3; i++) {
        fprintf(f, "\nPERSONA %d\nA QUIEN ADMIRO: %s\nPOR QUE LO ADMIRO: %s\n",
                i + 1, p->admiro[i], p->admirar[i]);
    }
    fprintf(f, "EN QUE ME GUSTARI A PARECERME A ELLOS: %s\n", p->parecer);
    fprintf(f, "EN QUE SE DIFERENCIAN DE MAS: %s\n", p->diferencia);

    fprintf(f, "\n------- REVISTAS, PROGRAMAS Y CANALES FAVORITOS -------\n");
    for (i = 0; i < 3; i++) fprintf(f, "PROGRAMA %d: %s\n", i + 1, p->canales[i]);
    fprintf(f, "CUAL ES MI FAVORITO: %s\n", p->favorito);
    fprintf(f, "QUE ES LO QUE MAS ME ATRAE DE EL: %s\n", p->tema);
    fprintf(f, "QUE TIPO DE CONTENIDO EVITO: %s\n", p->contenido);
    fprintf(f, "MI PROPIO PROGRAMA SERIA: %s\n", p->cuenta);

    fprintf(f, "\n------- HISTORIA, LIBRO O PELICULA FAVORITA -------\n");
    fprintf(f, "MI HISTORIA O PELICULA FAVORITA: %s\n", p->historia);
    fprintf(f, "QUE PASA EN ESA HISTORIA: %s\n", p->trama);
    fprintf(f, "QUE LE PASA AL PERSONAJE PRINCIPAL: %s\n", p->personaje);
    fprintf(f, "QUE PARTE SE PARECE A MI PROPIA VIDA: %s\n", p->vida);

    fprintf(f, "\n------- DICHO O LEMA FAVORITO -------\n");
    fprintf(f, "MI LEMA ES: %s\n", p->lema);
    fprintf(f, "DONDE LO ESCUCHAS: %s\n", p->donde);
    fprintf(f, "QUE SIGNIFICA PARA MAS: %s\n", p->explicar);
    fprintf(f, "EN QUE MOMENTO DE MI VIDA ME HA SERVIDO: %s\n", p->momento);

    fprintf(f, "\n------- RECUERDOS MAS TEMPRANOS -------\n");
    for (i = 0; i < 3; i++) {
        fprintf(f, "\nRECUERDO %d\nTITULO: %s\nRECUERDO: %s\nQUE SENTI EN ESE MOMENTO: %s\n",
                i + 1, p->titulo[i], p->recuerdo[i], p->sentir[i]);
    }

    fprintf(f, "\n------- MATERIAS ESCOLARES FAVORITAS -------\n");
    for (i = 0; i < 3; i++) {
        fprintf(f, "\nMATERIA FAVORITA %d: %s\nPOR QUE ME GUSTA: %s\n",
                i + 1, p->materia[i], p->gusta[i]);
    }
    fprintf(f, "\n------- MATERIAS QUE MENOS ME GUSTAN -------\n");
    for (i = 0; i < 3; i++) {
        fprintf(f, "\nMATERIA %d: %s\nPOR QUE NO ME GUSTA: %s\n",
                i + 1, p->materia_menos[i], p->menos[i]);
    }

    fprintf(f, "\n------- ACTIVIDAD EN TIEMPO LIBRE -------\n");
    fprintf(f, "QUE HAGO EN MI TIEMPO LIBRE: %s\n", p->actividades);
    fprintf(f, "ACTIVIDAD QUE SE ME DA BIEN: %s\n", p->distinto);

    fprintf(f, "\n------- CIERRE CONSTRUCCION DEL PROYECTO DE VIDA -------\n");
    fprintf(f, "YO SOY ALGUIEN QUE... %s\n", p->yo_soy);
    fprintf(f, "SITUACION O PREGUNTA A RESOLVER: %s\n", p->estudio_carrera);
    fprintf(f, "\nPROGRAMAS U OFICIOS PARA EXPLORAR:\n");
    for (i = 0; i < 3; i++) fprintf(f, "%d. %s\n", i + 1, p->carrera[i]);
    fprintf(f, "ACCION A TOMAR: %s\n", p->accion);
}

static void pv_resumen_analisis(FILE *f, const PV_Sesion *s) {
    int i, c;

    fprintf(f, "\n=============== ANALISIS DE TU PERFIL ===============\n");
    fprintf(f, "\n--- Intereses (RIASEC, test + tus textos, escala absoluta) ---\n");
    for (i = 0; i < PV_N_RIASEC; i++) {
        fprintf(f, "   %-13s ", pv_RIASEC_N[i]);
        pv_barra(f, s->riasec[i]);
        fprintf(f, " %3d%%\n", pv_pct_aprox(s->riasec[i]));
    }
    pv_texto_interes_mas_alto(f, s);

    fprintf(f, "\n--- Personalidad (Big Five, version corta y exploratoria) ---\n");
    for (i = 0; i < PV_N_BIG5; i++) {
        fprintf(f, "   %-22s ", pv_BIG5_N[i]);
        pv_barra(f, s->big5[i]);
        fprintf(f, " %3d%%\n", pv_pct_aprox(s->big5[i]));
    }
    fprintf(f, "\nTono emocional de tus relatos: %s (positivas: %d, dificiles: %d)\n",
            pv_mensaje_tono(s->tono), s->pos, s->neg);

    fprintf(f, "\n--- Cambio durante esta sesion (antes -> despues) ---\n");
    pv_linea_cambio(f, "Preocupacion por la decision", s->pre.preocupacion, s->post.preocupacion, 1);
    pv_linea_cambio(f, "Claridad", s->pre.claridad, s->post.claridad, 0);
    pv_linea_cambio(f, "Confianza", s->pre.confianza, s->post.confianza, 0);
    pv_linea_cambio(f, "Exploracion", s->pre.exploracion, s->post.exploracion, 0);
    pv_linea_cambio(f, "Compromiso", s->pre.compromiso, s->post.compromiso, 0);
    fprintf(f, "   (Son medidas de una sola sesion: no demuestran que la herramienta funcione.)\n");

    fprintf(f, "\n--- Areas sugeridas para EXPLORAR (no para decidir por ti) ---\n");
    if (!s->interes_previo) {
        fprintf(f, "(Modo exploracion: te muestro areas diversas porque aun no tienes "
                   "un interes definido.)\n");
    }
    for (i = 0; i < 3; i++) {
        c = s->rec[i];
        fprintf(f, "\n%d. %s  - afinidad orientativa %d%%  (te gusta imaginarla: %d/5)\n",
                i + 1, pv_CARR[c].nombre, pv_pct_aprox(s->afin[c]), s->gusto[i]);
        pv_explicar_carrera(f, s, c);
        pv_brechas_carrera(f, s, c);
    }
    fprintf(f, "\nPuntos en las simulaciones: %d - Nivel: %s\n",
            s->puntos, pv_nivel_puntos(s->puntos));
    fprintf(f, "Area que elegiste explorar primero: %s\n", pv_CARR[s->elegida].nombre);

    if (s->pre.preocupacion >= PV_CORTE_ALTO || s->post.preocupacion >= PV_CORTE_ALTO
        || s->tono <= -PV_TONO_UMBRAL) {
        fprintf(f, "\nATENCION PARA EL ORIENTADOR: se sugiere seguimiento personal "
                   "(preocupacion alta o tono emocional dificil). Esta herramienta no es "
                   "un diagnostico. La ausencia de este aviso tampoco descarta que el "
                   "estudiante necesite acompa amiento.\n");
    }
}

static void pv_imprimir_resumen(FILE *f, const PV_Sesion *s, int mostrar_nombre) {
    const PV_Proyecto *p = &s->p;

    fprintf(f, "\n=======================================\n");
    fprintf(f, "------- RESUMEN PROYECTO DE VIDA ------\n");
    fprintf(f, "=======================================\n\n");
    pv_resumen_datos(f, s, mostrar_nombre);
    pv_resumen_narrativa(f, p);
    pv_resumen_analisis(f, s);

    fprintf(f, "\n=======================================\n");
    fprintf(f, "ELABORADO POR EL ESTUDIANTE: %s\n",
            mostrar_nombre ? p->nombre_estudiante : "(omitido en el archivo)");
    fprintf(f, "DIRIGIDO POR EL ORIENTADOR: %s\n", p->orientador);
    fprintf(f, "FECHA DE APLICACION: %s\n", p->fecha_aplicacion);
    fprintf(f, "=======================================\n\n");
    fprintf(f, " ESTE PROYECTO DE VIDA FUE CONSTRUIDO JUNTO CON EL ESTUDIANTE!\n");
    fprintf(f, "Nota: los resultados son orientativos. La decision es tuya y se "
               "enriquece hablando con personas reales.\n");
}

/* ------------------------- SECCIONES NARRATIVAS (originales) ------------------------- */

static void pv_seccion_modelos(PV_Proyecto *p) {
    int i;

    printf("\n================================\n------- MODELOS A SEGUIR --------\n"
           "================================\n\n");
    for (i = 0; i < 3; i++) {
        if (p->edad < 14) {
            printf("Cuando eras peque o(a),  a que personaje admirabas mucho?\n");
            printf("(Piensa en personajes de series, videojuegos, redes sociales o superheroes)\n");
        } else {
            printf("Cuando eras peque o(a),  a quien admirabas mucho?\n");
            printf("(Puede ser alguien real como un familiar, profesor o artista)\n");
        }
        PV_PREG_N("Persona", i + 1, p->admiro[i]);
        PV_PREG(" Por que lo admiras?: ", p->admirar[i]);
        printf("\n");
    }
    printf("Si pudieras parecerte el dia de hoy a alguno de ellos,\n");
    PV_PREG(" en que te gustaria parecerte?: ", p->parecer);
    PV_PREG(" En que se diferencian esos modelos de ti tal como eres ahora?: ", p->diferencia);
}

static void pv_seccion_canales(PV_Proyecto *p) {
    int i;

    printf("\n====================================================\n"
           "------- REVISTAS, PROGRAMAS, CANALES FAVORITOS -----\n"
           "====================================================\n\n");
    for (i = 0; i < 3; i++) {
        if (p->edad < 14) {
            printf(" Que canales de YouTube, cuentas de TikTok, Twitch/Kick,\n"
                   "o videojuegos sigues con mas frecuencia?\n");
        } else {
            printf(" Que programas de TV, revistas, cuentas de redes sociales\n"
                   "o podcasts sigues con mas frecuencia?\n");
        }
        PV_PREG_N("Programa", i + 1, p->canales[i]);
        printf("\n");
    }
    PV_PREG("De esos,  cual es tu favorito?: ", p->favorito);
    PV_PREG(" Que es lo que mas te atrae de el?: ", p->tema);
    PV_PREG(" Que tipo de contenido evitas o te aburre por completo?: ", p->contenido);
    printf("Si tuvieras que crear tu propio programa, canal o cuenta,\n");
    PV_PREG(" de que tratara?: ", p->cuenta);
}

static void pv_seccion_historia(PV_Proyecto *p) {
    printf("\n===================================================\n"
           "------- HISTORIA, LIBRO O PELICULA FAVORITA -------\n"
           "===================================================\n\n");
    PV_PREG("Cuentame tu historia, libro, pelicula o serie favorita: ", p->historia);
    PV_PREG("En pocas frases,  que pasa en esa historia?: ", p->trama);
    PV_PREG(" Que le pasa al personaje principal al inicio y como termina?: ", p->personaje);
    PV_PREG(" Que parte de esa historia sientes que se parece a algo de tu propia vida?: ", p->vida);
}

static void pv_seccion_lema(PV_Proyecto *p) {
    printf("\n====================================\n------- DICHO O LEMA FAVORITO ------\n"
           "====================================\n\n");
    PV_PREG(" Tienes una frase, dicho, refran o lema que repites seguido?: ", p->lema);
    PV_PREG(" Donde lo escuchaste o de donde lo sacaste?: ", p->donde);
    PV_PREG(" Que significa esa frase para ti?: ", p->explicar);
    PV_PREG(" En que momento de tu vida esa frase te ha servido?: ", p->momento);
}

static void pv_seccion_recuerdos(PV_Proyecto *p) {
    int i;

    printf("\n=======================================\n------- RECUERDOS MAS TEMPRANOS -------\n"
           "=======================================\n\n");
    for (i = 0; i < 3; i++) {
        printf("Cuentame un recuerdo de cuando eras ni o(a), idealmente antes de los 6 o 7 a os.\n");
        PV_PREG("Ttulo del recuerdo: ", p->titulo[i]);
        PV_PREG_N("Recuerdo", i + 1, p->recuerdo[i]);
        PV_PREG(" Como te sentiste en ese momento?: ", p->sentir[i]);
        printf("\n");
    }
}

static void pv_seccion_materias(PV_Proyecto *p) {
    int i;

    printf("============================================\n------- MATERIAS ESCOLARES FAVORITAS -------\n"
           "============================================\n\n");
    for (i = 0; i < 3; i++) {
        printf(" Cual es una de tus materias escolares favoritas?\n");
        PV_PREG_N("Materia", i + 1, p->materia[i]);
        PV_PREG(" Por que te gusta esa materia?: ", p->gusta[i]);
        printf("\n");
    }
    for (i = 0; i < 3; i++) {
        printf(" Cual es una de las materias que menos te gusta?\n");
        PV_PREG_N("Materia", i + 1, p->materia_menos[i]);
        PV_PREG(" Por que no te gusta esa materia?: ", p->menos[i]);
        printf("\n");
    }
}

static void pv_seccion_tiempo_libre(PV_Proyecto *p) {
    printf("============================================\n------- ACTIVIDADES EN TIEMPO LIBRE --------\n"
           "============================================\n\n");
    PV_PREG("Cuando tienes tiempo libre,  en que actividades te involucras?: ", p->actividades);
    PV_PREG(" Hay alguna actividad en la que digan que se te da bien?: ", p->distinto);
}

static void pv_seccion_cierre(PV_Proyecto *p) {
    int i;

    printf("\n========================================================\n"
           "------- CIERRE CONSTRUCCION DEL PROYECTO DE VIDA ------\n"
           "========================================================\n\n");
    PV_PREG("Yo soy alguien que... ", p->yo_soy);
    PV_PREG(" Que situacion o pregunta de tu historia quieres resolver en tu vida?: ", p->estudio_carrera);
    for (i = 0; i < 3; i++) {
        printf("\nDame un campo, programa academico u oficio que te gustaria explorar.\n");
        PV_PREG_N("Opcion", i + 1, p->carrera[i]);
    }
    PV_PREG("\n Que accion peque a puedes tomar en las proximas dos semanas?: ", p->accion);
}

static void pv_seccion_narrativa(PV_Proyecto *p) {
    pv_seccion_modelos(p);
    pv_seccion_canales(p);
    pv_seccion_historia(p);
    pv_seccion_lema(p);
    pv_seccion_recuerdos(p);
    pv_seccion_materias(p);
    pv_seccion_tiempo_libre(p);
    pv_seccion_cierre(p);
}

/* ------------------------- F5: TESTS RIASEC / BIG FIVE / COMPETENCIAS ------------------------- */

static void pv_aplicar_tests(PV_Sesion *s) {
    int i, a, b;

    printf("\n=============== TEST DE INTERESES (RIASEC) ===============\n");
    printf(" Que tanto te atrae cada actividad? (1 nada ... 5 muchisimo)\n");
    for (i = 0; i < PV_N_RIASEC; i++) {
        printf("\n%s\n", pv_RIASEC_Q[i]);
        s->riasec_dir[i] = (pv_leer_entero("   Tu respuesta (1-5): ", 1, 5) - 1) / 4.0;
    }

    printf("\n=============== PERSONALIDAD (version corta) ===============\n");
    printf(" Que tanto te describe cada frase? (1 nada ... 5 totalmente)\n");
    for (i = 0; i < PV_N_BIG5; i++) {
        printf("\n%s\n", pv_BIG5_Q[2 * i]);
        a = pv_leer_entero("   Tu respuesta (1-5): ", 1, 5);
        printf("%s\n", pv_BIG5_Q[2 * i + 1]);
        b = pv_leer_entero("   Tu respuesta (1-5): ", 1, 5);
        /* Promedio del item directo (a) y el invertido (6 - b), llevado a 0..1 */
        s->big5[i] = ((a + (6 - b)) / 2.0 - 1.0) / 4.0;
    }

    printf("\n=============== AUTOEVALUACION DE COMPETENCIAS ===============\n");
    printf(" Como te ves hoy en cada competencia? (1 muy bajo ... 5 muy alto)\n");
    for (i = 0; i < PV_N_COMP; i++) {
        printf("\n%s\n", pv_COMP_N[i]);
        s->autoeval[i] = pv_leer_entero("   Tu respuesta (1-5): ", 1, 5);
    }

    printf("\n=============== TUS PRIORIDADES ===============\n");
    printf("Al sugerirte areas,  que debe pesar mas?\n"
           "1 = lo que me gusta (intereses) ... 5 = como soy (personalidad)\n");
    s->w_pers = PV_W_PERS_BASE + PV_W_PERS_PASO * (pv_leer_entero("   Tu eleccion (1-5): ", 1, 5) - 1);
    s->interes_previo = pv_leer_entero("\n Ya tienes en mente alguna carrera, programa u oficio que te "
                                    "interese? (1 = si , 0 = no): ", 0, 1);
}

/* ================================== MAIN ================================== */

/* F1: privacidad, edad, consentimiento (con representante legal si es menor) y alias */
static void pv_pedir_alias(PV_Sesion *s) {
    char nombre[PV_RUTA_MAX];

    for (;;) {
        PV_PREG("Escribe un codigo personal (una palabra o apodo, sin tu nombre real): ", s->alias);
        pv_limpiar_alias(s->alias);
        if (!s->consentimiento) break;
        pv_ruta(nombre, sizeof nombre, "seguimiento", s->alias, "csv");
        if (!pv_existe_archivo(nombre)) break;
        printf("Ya existe un historial con el codigo '%s'.\n", s->alias);
        if (pv_leer_entero(" Eres tu quien lo creas? (1 = si , continuar; 0 = elegir otro codigo): ", 0, 1)) break;
        if (feof(stdin)) break;
    }
    s->id_anon = strcmp(s->alias, "anonimo") ? pv_hash_alias(s->alias) : 0;
}

static void pv_pedir_consentimiento(PV_Sesion *s) {
    PV_Proyecto *p = &s->p;

    printf("PRIVACIDAD: tus respuestas se procesan en este equipo y no se envian a ningun servidor.\n");
    printf("Si lo autorizas, se guardan localmente (sin cifrar) estos archivos:\n");
    printf("  - tu seguimiento, con un codigo y no tu nombre;\n");
    printf("  - datos anonimos para mejorar las sugerencias y evaluar la herramienta;\n");
    printf("  - un resumen para tu orientador(a), que incluye tus respuestas escritas\n");
    printf("    (y tu nombre real solo si tu lo decides).\n\n");

    p->edad = pv_leer_entero("Ingrese su edad: ", 5, 99);
    s->consentimiento = pv_leer_entero(" Autorizas guardar estos archivos? (1 = si , 0 = no): ", 0, 1);
    if (s->consentimiento && p->edad < 18) {
        printf("Como eres menor de edad, la Ley 1581 de 2012 exige la autorizacion de tu\n");
        printf("representante legal para tratar tus datos personales.\n");
        s->consentimiento = pv_leer_entero(" Tu madre, padre o representante legal autoriza guardar "
                                        "los archivos? (1 = si, 0 = no): ", 0, 1);
        if (!s->consentimiento) printf("Entendido: no se guardara ningun archivo.\n");
    }
    pv_pedir_alias(s);
    if (s->consentimiento) {
        s->incluir_nombre = pv_leer_entero(" Incluir tu nombre real en el resumen guardado? "
                                        "(1 = si , 0 = no): ", 0, 1);
        pv_cargar_historial(s);
    } else {
        s->n_sesion = 1;
    }
}

static void pv_pedir_datos_generales(PV_Sesion *s) {
    PV_Proyecto *p = &s->p;
    char buffer[20];

    PV_PREG("\nIngrese su nombre: ", p->nombre_estudiante);
    p->semestre = pv_leer_entero(" En que semestre esta?: ", 1, 20);
    PV_PREG("Nombre de la institucion educativa donde estudia: ", p->institucion);
    PV_PREG("Fecha de hoy (Enter para usar la del sistema): ", p->fecha_aplicacion);
    if (p->fecha_aplicacion[0] == '\0') {
        pv_fecha_hoy(p->fecha_aplicacion, sizeof p->fecha_aplicacion);
    }
    PV_PREG("Escriba el nombre de su orientador: ", p->orientador);
    printf("Modalidad de su asesoria vocacional:\n");
    PV_PREG("I para individual, G para grupal: ", buffer);
    p->modalidad = (buffer[0] == 'g' || buffer[0] == 'G') ? 'G' : 'I';
}

static void pv_mostrar_analisis(PV_Sesion *s) {
    int i;

    printf("\n=============== ANALIZANDO TUS RESPUESTAS ===============\n");
    pv_analizar_texto_riasec(s);
    pv_combinar_riasec(s);
    pv_analizar_emocion(s);
    if (s->hay_texto) {
        printf("Palabras clave que detecte en tus respuestas: ");
        for (i = 0; i < s->n_det; i++) {
            printf("%s%s", s->det[i], i + 1 < s->n_det ? ", " : "\n");
        }
    } else {
        printf("No detecte palabras clave en tus textos; usaron solo tus respuestas de los tests.\n");
    }
    printf("%s\n", pv_mensaje_tono(s->tono));
    pv_razonar_por_casos(s);
    if (s->n_casos < PV_K_VECINOS) {
        printf("(Aun hay pocos casos guardados (%d); uso perfiles tipicos y tus tests.)\n", s->n_casos);
    }
    pv_calcular_afinidades(s);
    pv_elegir_recomendaciones(s);
}

static void pv_mostrar_recomendaciones(const PV_Sesion *s) {
    int i;

    printf("\n=============== A REAS PARA EXPLORAR ===============\n");
    if (!s->interes_previo) {
        printf("(Modo eploracion: sin interes previo, te muestro areas distintas para comparar.)\n");
    }
    for (i = 0; i < 3; i++) {
        printf("\n%d. %s  (afinidad orientativa %d%%)\n",
               i + 1, pv_CARR[s->rec[i]].nombre, pv_pct_aprox(s->afin[s->rec[i]]));
        pv_explicar_carrera(stdout, s, s->rec[i]);
    }
}

static void pv_guardar_archivos(PV_Sesion *s) {
    char nombre[PV_RUTA_MAX];
    FILE *f;
    int ok, fallo = 0;

    /* Un resumen por sesión: antes se sobrescribía el de la sesión anterior */
    snprintf(nombre, sizeof nombre, "resumen_%s_s%d.txt", s->alias, s->n_sesion);
    f = fopen(nombre, "w");
    ok = 0;
    if (f) {
        pv_imprimir_resumen(f, s, s->incluir_nombre);
        ok = pv_cerrar_ok(f);
    }
    if (ok) printf("Resumen guardado en %s\n", nombre);
    else { printf("AVISO: no se pudo guardar el resumen en %s\n", nombre); fallo = 1; }

    if (!pv_guardar_seguimiento(s)) {
        printf("AVISO: no se pudo guardar el seguimiento.\n");
        fallo = 1;
    }
    if (!pv_guardar_evidencia(s)) {
        printf("AVISO: no se pudo guardar la evidencia anonima.\n");
        fallo = 1;
    }
    if (!pv_guardar_caso(s)) {
        printf("AVISO: no se pudo guardar el caso anonimo.\n");
        fallo = 1;
    }
    if (fallo) {
        printf("Revisa que la carpeta tenga permiso de escritura y vuelve a intentarlo.\n");
    } else {
        printf("Seguimiento y datos anonimos guardados. Vuelve en unas semanas con el mismo codigo.\n");
    }
}

void pv_ejecutar(void) {
    static PV_Sesion S;
    PV_Sesion *s = &S;
    PV_Proyecto *p = &s->p;
    int i, op;

    /* S es static: se limpia para poder repetir el módulo desde el menú */
    memset(s, 0, sizeof *s);

    printf("=============================================\n");
    printf("------- BIENVENIDO A SU PROYECTO DE VIDA ---\n");
    printf("-------   VERSION 2.1 CON ORIENTACION  ----\n");
    printf("=============================================\n\n");

    pv_pedir_consentimiento(s);   /* F1 */
    pv_pedir_datos_generales(s);

    /* F3: medicion previa */
    pv_aplicar_chequeo(&s->pre, " COMO TE SIENTES HOY? (antes de empezar)");
    printf("\nTu nivel de preocupación por la decision hoy es %s "
           "(indice orientativo, no clinico).\n", pv_nivel_preocupacion(s->pre.preocupacion));
    if (s->pre.preocupacion >= PV_CORTE_ALTO) {
        printf("Gracias por contarlo. Hablar con tu orientador(a) puede ayudarte; "
               "aque iremos paso a paso.\n");
    }

    pv_seccion_narrativa(p);
    pv_aplicar_tests(s);
    pv_mostrar_analisis(s);
    pv_mostrar_recomendaciones(s);

    /* F10: simulaciones */
    printf("\n=============== PRUEBA UN DI A EN ESA AREA ===============\n");
    printf("Resolveras una situacion corta de cada area y ganaras puntos.\n");
    for (i = 0; i < 3; i++) pv_simular(s, i);
    printf("\nPuntos totales: %d - Nivel: %s\n", s->puntos, pv_nivel_puntos(s->puntos));
    pv_reordenar_por_gusto(s);

    printf("\n=============== BRECHAS Y PLAN DE ACCION ===============\n");
    for (i = 0; i < 3; i++) {
        printf("\n%d. %s\n", i + 1, pv_CARR[s->rec[i]].nombre);
        pv_brechas_carrera(stdout, s, s->rec[i]);
    }

    /* F3: medicion posterior */
    pv_aplicar_chequeo(&s->post, " COMO TE SIENTES AHORA? (despues de la sesion)");

    printf("\n Con cual area te gustaria empezar a explorar?\n");
    for (i = 0; i < 3; i++) printf("  %d) %s\n", i + 1, pv_CARR[s->rec[i]].nombre);
    op = pv_leer_entero("Tu eleccion (1-3): ", 1, 3);
    s->elegida = s->rec[op - 1];
    s->pos_elegida = op;

    pv_imprimir_resumen(stdout, s, 1);

    /* Archivos locales (solo con consentimiento) */
    if (s->consentimiento) pv_guardar_archivos(s);
}


/* ========================================================================== */
/* MÓDULO 2: ORIENTAVIDA+ 2.1 - ENTREVISTA NARRATIVA (prefijo ov_ / OV_)      */
/* ========================================================================== */

#define OV_APP_VERSION       "2.1"
#define OV_APP_NOMBRE        "OrientaVida+"
#define OV_ENV_CLAVE         "ORIENTAVIDA_CLAVE"
#define OV_ARCH_REGISTRO     "registro_sesiones_v21.csv"
#define OV_ARCH_AUTOSAVE     "autosave_temp.bin"
#define OV_ARCH_AUTOSAVE_TMP "autosave_temp.tmp"
#define OV_ENCABEZADO_CSV    "fecha;codigo;edad;areas;R;I;A;S;E;C;" \
                          "coincidencia;senales;urgentes;campos;proximo_paso"
#define OV_N_CAMPOS_CSV      15

#define OV_N_RIASEC      6
#define OV_N_TOP         3
#define OV_N_BLOQUES     9
#define OV_MIN_PALABRA   4        /* longitud mínima para palabras puente   */
#define OV_MAX_PALABRAS  150      /* palabras únicas por texto comparado    */
#define OV_LONG_PALABRA  32
#define OV_COH_BAJA      25       /* umbrales heurísticos, NO validados     */
#define OV_COH_MEDIA     45
#define OV_MIN_COINCID   5        /* bajo este total se advierte cautela    */

/*--------------------- límites de búferes -------------------------*/
#define OV_L_NOMBRE   80
#define OV_L_CODIGO   21
#define OV_L_GRADO    40
#define OV_L_INST     80
#define OV_L_FECHA    12
#define OV_L_ORIENT   80
#define OV_L_PERSONA  80
#define OV_L_TITULO   80
#define OV_L_CORTO   100
#define OV_L_SENT    160
#define OV_L_LEMA    160
#define OV_L_MEDIO   400
#define OV_L_LARGO   600
#define OV_L_TEXTO  2048          /* concatenación de varias respuestas     */

/* Códigos de retorno de cada bloque de la entrevista. */
enum { OV_B_OK = 0, OV_B_EOF = 1, OV_B_SIN_CONSENTIMIENTO = 2 };

/*--------------------- estructura de la entrevista ----------------*/
struct OV_Modelo  { char quien[OV_L_PERSONA]; char admira[OV_L_MEDIO]; };
struct OV_Recuerdo { char titulo[OV_L_TITULO]; char escena[OV_L_MEDIO];
                  char sentimiento[OV_L_SENT]; };

struct OV_Entrevista {
    /* bloque 1: datos generales y consentimiento */
    char nombre[OV_L_NOMBRE], codigo[OV_L_CODIGO], grado[OV_L_GRADO];
    char institucion[OV_L_INST], fecha[OV_L_FECHA], orientador[OV_L_ORIENT];
    char motivo[OV_L_LARGO];
    int  edad, modalidad, consentimiento, autorizacionAcudiente;
    /* bloque familiar opcional */
    int  tieneFamilia;
    char famQuien[OV_L_PERSONA], famFortaleza[OV_L_MEDIO], famPreocupa[OV_L_MEDIO];
    /* bloque 2: modelos a seguir */
    struct OV_Modelo modelo[3];
    int  nmodelos;
    char parecido[OV_L_MEDIO], diferencia[OV_L_MEDIO];
    /* bloque 3: contenidos favoritos */
    char contenidos[OV_L_MEDIO], favorito[OV_L_CORTO], atrae[OV_L_MEDIO];
    char evita[OV_L_MEDIO], propio[OV_L_MEDIO];
    /* bloque 4: historia favorita */
    char historia[OV_L_CORTO], trama[OV_L_LARGO], iniciofin[OV_L_LARGO];
    char parevida[OV_L_LARGO];
    /* bloque 5: lema */
    char lema[OV_L_LEMA], origen[OV_L_MEDIO], significa[OV_L_LARGO], momentos[OV_L_MEDIO];
    /* bloque 6: recuerdos tempranos */
    struct OV_Recuerdo recuerdo[3];
    /* bloque 7: materias y tiempo libre */
    char matfav[OV_L_MEDIO], matdif[OV_L_MEDIO], libre[OV_L_MEDIO], talento[OV_L_MEDIO];
    char tercero[OV_L_MEDIO];            /* verificación cruzada (< 18)     */
    /* bloque 9: cierre */
    int  nfrases;
    char yo[5][OV_L_MEDIO];
    char problema[OV_L_LARGO], campos[OV_L_MEDIO], paso[OV_L_MEDIO];
    /* resultados calculados */
    int  riasec[OV_N_RIASEC];            /* coincidencias brutas R I A S E C */
    int  pct[OV_N_RIASEC];               /* porcentaje sobre el total        */
    int  totalCoinc;                  /* suma de coincidencias            */
    int  hayPerfil;                   /* 0 si no hubo ninguna             */
    int  top[OV_N_TOP];                  /* índices ordenados; -1 si no hay  */
    char disparadores[OV_N_RIASEC][120]; /* palabras que dispararon la letra */
    int  coherencia;                  /* 0..100                           */
    char puentes[200];                /* palabras puente detectadas       */
    int  nSenales, nUrgentes;         /* tamizaje de bienestar            */
    char senalesLista[200];
};

/*=================== 1. ENTRADA SEGURA ============================*/
/* Recorta una cadena UTF-8 que quedó cortada a mitad de un carácter. */
static void ov_recortarUtf8(char *buf)
{
    size_t len = strlen(buf), i, need;
    unsigned char lead;

    if (len == 0 || (unsigned char)buf[len - 1] < 0x80) return;
    i = len - 1;
    while (i > 0 && ((unsigned char)buf[i] & 0xC0) == 0x80) i--;
    lead = (unsigned char)buf[i];
    need = (lead >= 0xF0) ? 4 : (lead >= 0xE0) ? 3 : (lead >= 0xC0) ? 2 : 1;
    if (len - i < need) buf[i] = '\0';
}

/* Lee una línea. Devuelve 0 en EOF. Si la línea excede el búfer, el
   sobrante se DESCARTA (no contamina la respuesta siguiente) y se avisa. */
static int ov_leer(char *buf, int n)
{
    size_t len;
    int c, sobrante = 0;

    if (!fgets(buf, n, stdin)) { buf[0] = '\0'; return 0; }
    len = strcspn(buf, "\r\n");
    if (buf[len] != '\0') { buf[len] = '\0'; return 1; }
    if (feof(stdin)) return 1;                 /* última línea sin '\n' */
    while ((c = getchar()) != '\n' && c != EOF) sobrante = 1;
    if (sobrante) {
        ov_recortarUtf8(buf);
        printf("  (Aviso: la respuesta era muy larga y se recorta a %d caracteres.)\n",
               n - 1);
    }
    return 1;
}

static int ov_soloEspacios(const char *s)
{
    for (; *s; s++) if (!isspace((unsigned char)*s)) return 0;
    return 1;
}

static int ov_preguntar(const char *msg, char *buf, int n)
{
    printf("%s", msg);
    return ov_leer(buf, n);
}

static int ov_preguntarObligatoria(const char *msg, char *buf, int n)
{
    for (;;) {
        if (!ov_preguntar(msg, buf, n)) return 0;
        if (!ov_soloEspacios(buf)) return 1;
        printf("  (Este dato es obligatorio.)\n");
    }
}

/* Entero validado en [min,max]. Devuelve 0 en EOF, 1 si leyó el valor. */
static int ov_leerEntero(const char *mensaje, int min, int max, int *out)
{
    char linea[64];
    for (;;) {
        char *fin;
        long v;
        printf("%s", mensaje);
        if (!ov_leer(linea, (int)sizeof linea)) return 0;
        errno = 0;
        v = strtol(linea, &fin, 10);
        if (fin != linea && errno != ERANGE) {
            while (isspace((unsigned char)*fin)) fin++;
            if (*fin == '\0' && v >= min && v <= max) {
                *out = (int)v;
                return 1;
            }
        }
        printf("  (Ingrese un numero entero entre %d y %d)\n", min, max);
    }
}

/* Pregunta s/n. Devuelve 0 en EOF; el resultado queda en *out. */
static int ov_leerSiNo(const char *mensaje, int *out)
{
    char linea[16];
    for (;;) {
        int c;
        printf("%s (s/n): ", mensaje);
        if (!ov_leer(linea, (int)sizeof linea)) return 0;
        c = tolower((unsigned char)linea[0]);
        if (c == 's') { *out = 1; return 1; }
        if (c == 'n') { *out = 0; return 1; }
        printf("  (Responda s o n)\n");
    }
}

/* Código de estudiante: 3 a 20 caracteres [A-Za-z0-9_-]. */
static int ov_leerCodigo(const char *msg, char *buf, int n)
{
    for (;;) {
        size_t i, len;
        int ok = 1;
        if (!ov_preguntar(msg, buf, n)) return 0;
        len = strlen(buf);
        if (len < 3) ok = 0;
        for (i = 0; ok && i < len; i++)
            if (!isalnum((unsigned char)buf[i]) && buf[i] != '-' && buf[i] != '_')
                ok = 0;
        if (ok) return 1;
        printf("  (Use 3 a %d letras, numeros, '-' o '_'; sin espacios.)\n", n - 1);
    }
}

/* Atajos para los bloques: propagan el EOF hacia arriba. */
#define OV_PREGUNTA(msg, campo) \
    do { if (!ov_preguntar((msg), (campo), (int)sizeof (campo))) return OV_B_EOF; } while (0)
#define OV_OBLIGATORIA(msg, campo) \
    do { if (!ov_preguntarObligatoria((msg), (campo), (int)sizeof (campo))) return OV_B_EOF; } while (0)
#define OV_ENTERO(msg, min, max, var) \
    do { if (!ov_leerEntero((msg), (min), (max), &(var))) return OV_B_EOF; } while (0)
#define OV_SI_NO(msg, var) \
    do { if (!ov_leerSiNo((msg), &(var))) return OV_B_EOF; } while (0)

/*=================== 2. NORMALIZACIÓN DE TEXTO ====================*/
/* Tabla para el segundo byte (0x80..0xBF) de los caracteres UTF-8 que
   empiezan con 0xC3 (bloque Latin-1): À-ÿ -> letra base. '.' = sin
   equivalencia (se deja el carácter tal cual).                       */
static const char ov_MAPA_LATIN1[65] =
    "aaaaaaac" "eeeeiiii" "dnooooo." "ouuuuy.s"    /* 0x80-0x9F  À-ß */
    "aaaaaaac" "eeeeiiii" "dnooooo." "ouuuuy.y";   /* 0xA0-0xBF  à-ÿ */

/* Convierte a minúsculas y quita tildes, diéresis y eñes:
   á é í ó ú ü ñ (y sus mayúsculas) -> a e i o u u n.                  */
static void ov_normalizar(char *dst, const char *src, int cap)
{
    int i = 0, j = 0;
    while (src[i] != '\0' && j < cap - 1) {
        unsigned char c = (unsigned char)src[i];
        if (c == 0xC3 && src[i + 1] != '\0') {
            unsigned char c2 = (unsigned char)src[i + 1];
            char out = (c2 >= 0x80 && c2 <= 0xBF) ? ov_MAPA_LATIN1[c2 - 0x80] : '.';
            if (out != '.') { dst[j++] = out; i += 2; continue; }
        }
        dst[j++] = (char)tolower(c);
        i++;
    }
    dst[j] = '\0';
}

/* Busca 'clave' en 'texto' (ya normalizado) SOLO al inicio de palabra. */
static const char *ov_buscarDesde(const char *texto, const char *desde,
                               const char *clave)
{
    const char *p = desde;
    while ((p = strstr(p, clave)) != NULL) {
        if (p == texto || !isalnum((unsigned char)p[-1])) return p;
        p++;
    }
    return NULL;
}

/* Agrega 'item' a una lista "a, b, c" sin duplicar y sin desbordar. */
static int ov_agregarALista(char *lista, int cap, const char *item)
{
    size_t li = strlen(item), ll = strlen(lista);
    const char *p = lista;
    while ((p = strstr(p, item)) != NULL) {
        int inicio = (p == lista) || (p >= lista + 2 && p[-1] == ' ' && p[-2] == ',');
        int final  = (p[li] == '\0') || (p[li] == ',');
        if (inicio && final) return 0;                 /* ya estaba */
        p++;
    }
    if (ll + li + 3 > (size_t)cap) return 0;           /* no cabe   */
    if (ll > 0) { lista[ll++] = ','; lista[ll++] = ' '; }
    memcpy(lista + ll, item, li + 1);
    return 1;
}

/* Cuenta cuántas claves aparecen (cada una una sola vez) y anota cuáles. */
static int ov_contarClaves(const char *texto, const char *const claves[], int n,
                        char *disp, int capDisp)
{
    int k, total = 0;
    for (k = 0; k < n; k++)
        if (ov_buscarDesde(texto, texto, claves[k])) {
            total++;
            if (disp) ov_agregarALista(disp, capDisp, claves[k]);
        }
    return total;
}

/* Concatena s al final de dst (separado por espacio) sin desbordar. */
static void ov_anexar(char *dst, size_t cap, const char *s)
{
    size_t len = strlen(dst);
    if (len + 2 >= cap) return;
    dst[len++] = ' ';
    snprintf(dst + len, cap - len, "%s", s);
}

/*=================== 3. F1: TEMAS RIASEC POR PALABRAS CLAVE =======*/
/* Tipos de Holland: R=Realista I=Investigativo A=Artístico S=Social
   E=Emprendedor C=Convencional. Las claves son PREFIJOS de palabra, ya
   sin tildes (p. ej. "ensen" reconoce enseñar, enseñanza...).          */
static const char *const ov_CLAVES_R[] = {
    "reparar","construcc","alban","mecanic","deport","afuera","herramien",
    "maquin","plantas","plantar","cultivo","animal","manual","futbol",
    "electri","carro","moto","soldar","carpinter","agricul","ganader",
    "ciclis","atletis","cuerpo","ejercicio","entrenar","aire libre","jardin" };
static const char *const ov_CLAVES_I[] = {
    "ciencia","investig","experiment","pregunt","matemat","fisic","quimic",
    "biolog","analiz","descubr","tecnolog","programar","programacion",
    "programador","robot","astronom","geolog","medicin","laborator","datos",
    "computa","informatic","inteligencia artificial","cuerpo humano",
    "espacio","universo","enfermedad","virus" };
static const char *const ov_CLAVES_A[] = {
    "arte","dibuj","musica","dise","creativ","escrib","audiovisual",
    "editar video","fotograf","teatro","pintur","novela","pelicul","cantar",
    "baile","cine","moda","actor","actriz","poema","poesia","anime","comic",
    "edicion","montaje","artistic","instrumento","guitarra","cuento",
    "taller de arte" };
static const char *const ov_CLAVES_S[] = {
    "ayud","ensen","explic","cuidar","ninos","ninas","personas","convers",
    "escuch","salud","psicolog","trabajo social","trabajador social",
    "sociolog","veterinar","enfermer","maestr","profesor","orient",
    "comunid","voluntari","apoyo","proteger","abogad","justicia",
    "linguistica" };
static const char *const ov_CLAVES_E[] = {
    "lider","vender","negocio","emprend","competi","dirig","polit","dinero",
    "gerente","empresa","mercado","ventas","campana","candidat","organiz",
    "evento","festival","microemp","jefe","riesgo","convencer","publico",
    "publicid" };
static const char *const ov_CLAVES_C[] = {
    "orden","lista","numer","archivo","administ","detalle","planif",
    "horario","contab","estadistic","excel","regist","catalog","inventari",
    "metod","regla","calendario","agenda","clasific","rutina","normas",
    "leyes","coleccion" };

struct OV_AreaClaves { const char *const *claves; int n; };
#define OV_AREA(arr) { arr, (int)(sizeof arr / sizeof arr[0]) }
static const struct OV_AreaClaves ov_AREAS[OV_N_RIASEC] = {
    OV_AREA(ov_CLAVES_R), OV_AREA(ov_CLAVES_I), OV_AREA(ov_CLAVES_A),
    OV_AREA(ov_CLAVES_S), OV_AREA(ov_CLAVES_E), OV_AREA(ov_CLAVES_C) };

static const char ov_RIASEC_LETRAS[] = "RIASEC";
static const char *const ov_NOMBRE_RIASEC[OV_N_RIASEC] = {
    "Realista (hacer, tecnica, aire libre)",
    "Investigativo (investigar, ciencia, analizar)",
    "Artístico (crear, arte, expresion)",
    "Social (ayudar, enseñar, cuidar)",
    "Emprendedor (liderar, vender, emprender)",
    "Convencional (organizar, datos, orden)" };

static char ov_letraArea(int i)
{
    return (i >= 0 && i < OV_N_RIASEC) ? ov_RIASEC_LETRAS[i] : '-';
}

static void ov_sumarBloque(const char *resp, struct OV_Entrevista *e)
{
    char norm[OV_L_LARGO];
    int a;
    ov_normalizar(norm, resp, (int)sizeof norm);
    for (a = 0; a < OV_N_RIASEC; a++)
        e->riasec[a] += ov_contarClaves(norm, ov_AREAS[a].claves, ov_AREAS[a].n,
                                     e->disparadores[a],
                                     (int)sizeof e->disparadores[a]);
}

/* Ordena los N_TOP primeros índices con puntaje > 0 (-1 si no hay). */
static void ov_ordenarTop(const int sc[OV_N_RIASEC], int top[OV_N_TOP])
{
    int usado[OV_N_RIASEC] = {0};
    for (int k = 0; k < OV_N_TOP; k++) {
        int mejor = -1;
        for (int i = 0; i < OV_N_RIASEC; i++)
            if (!usado[i] && sc[i] > 0 && (mejor < 0 || sc[i] > sc[mejor]))
                mejor = i;
        top[k] = mejor;
        if (mejor >= 0) usado[mejor] = 1;
    }
}

static void ov_calcularRIASEC(struct OV_Entrevista *e)
{
    int i;
    memset(e->riasec, 0, sizeof e->riasec);
    memset(e->disparadores, 0, sizeof e->disparadores);
    ov_sumarBloque(e->contenidos, e);
    ov_sumarBloque(e->atrae,      e);
    ov_sumarBloque(e->propio,     e);
    ov_sumarBloque(e->matfav,     e);
    ov_sumarBloque(e->libre,      e);
    ov_sumarBloque(e->talento,    e);
    ov_sumarBloque(e->campos,     e);
    ov_sumarBloque(e->parecido,   e);

    e->totalCoinc = 0;
    for (i = 0; i < OV_N_RIASEC; i++) e->totalCoinc += e->riasec[i];
    e->hayPerfil = e->totalCoinc > 0;
    for (i = 0; i < OV_N_RIASEC; i++)
        e->pct[i] = e->hayPerfil
            ? (e->riasec[i] * 100 + e->totalCoinc / 2) / e->totalCoinc : 0;
    ov_ordenarTop(e->riasec, e->top);
}

/* Las tres letras dominantes como texto ("RIA"; '-' si no hay).      */
static void ov_textoTop(const struct OV_Entrevista *e, char out[OV_N_TOP + 1])
{
    for (int k = 0; k < OV_N_TOP; k++) out[k] = ov_letraArea(e->top[k]);
    out[OV_N_TOP] = '\0';
}

/*=================== 4. F2: COINCIDENCIA DE VOCABULARIO ===========*/
static const char *const ov_STOPWORDS[] = {
    "para","como","cuando","porque","donde","quien","cuales","este","esta",
    "esto","eso","ella","ellos","nosotros","ustedes","tambien","entonces",
    "despues","antes","siempre","nunca","aunque","mientras","desde","hasta",
    "entre","sobre","segun","aqui","alli","ahora","luego","hace","hacen",
    "voy","fue","ser","soy","era","tengo","tiene","son","mas","menos","muy",
    "pero","ello","haya","sido","estar","ver","cosas","cosa","algo",
    "alguien","todo","toda","todos","todas","nada","otro","otra" };

static int ov_esVacia(const char *w)
{
    size_t k;
    for (k = 0; k < sizeof ov_STOPWORDS / sizeof ov_STOPWORDS[0]; k++)
        if (strcmp(w, ov_STOPWORDS[k]) == 0) return 1;
    return 0;
}

/* Extrae el siguiente token alfabético de src desde *pos. */
static int ov_siguienteToken(const char *src, int *pos, char *tok, int cap)
{
    int j = 0;
    while (src[*pos] != '\0' && !isalpha((unsigned char)src[*pos])) (*pos)++;
    while (src[*pos] != '\0' && isalpha((unsigned char)src[*pos])) {
        if (j < cap - 1) tok[j++] = src[*pos];
        (*pos)++;                       /* descarta lo que no cabe */
    }
    tok[j] = '\0';
    return j;
}

static int ov_estaEnConjunto(char set[][OV_LONG_PALABRA], int n, const char *w)
{
    for (int i = 0; i < n; i++)
        if (strcmp(set[i], w) == 0) return 1;
    return 0;
}

/* Conjunto de palabras ÚNICAS, útiles y de longitud suficiente. */
static int ov_conjuntoPalabras(const char *norm, char set[][OV_LONG_PALABRA], int max)
{
    char tok[OV_LONG_PALABRA];
    int pos = 0, n = 0;
    while (n < max && ov_siguienteToken(norm, &pos, tok, (int)sizeof tok)) {
        if ((int)strlen(tok) < OV_MIN_PALABRA || ov_esVacia(tok) ||
            ov_estaEnConjunto(set, n, tok)) continue;
        strcpy(set[n++], tok);
    }
    return n;
}

/* Coeficiente de solapamiento: 100*|A n B| / min(|A|,|B|), siempre en
   [0,100] porque A y B son conjuntos. Anota las palabras puente.       */
static double ov_similitud(const char *a, const char *b,
                        char *puentes, int capPuentes)
{
    char na[OV_L_TEXTO], nb[OV_L_TEXTO];
    char setA[OV_MAX_PALABRAS][OV_LONG_PALABRA], setB[OV_MAX_PALABRAS][OV_LONG_PALABRA];
    int  nA, nB, i, comunes = 0, den;

    ov_normalizar(na, a, (int)sizeof na);
    ov_normalizar(nb, b, (int)sizeof nb);
    nA = ov_conjuntoPalabras(na, setA, OV_MAX_PALABRAS);
    nB = ov_conjuntoPalabras(nb, setB, OV_MAX_PALABRAS);
    for (i = 0; i < nB; i++)
        if (ov_estaEnConjunto(setA, nA, setB[i])) {
            comunes++;
            if (puentes) ov_agregarALista(puentes, capPuentes, setB[i]);
        }
    den = (nA < nB) ? nA : nB;
    return (den > 0) ? (comunes * 100.0 / den) : 0.0;
}

/* Promedio de solapamiento entre pares de bloques temáticamente
   relacionados (recuerdos<->modelos, modelos<->habilidades,
   guion<->proyecto, consejo<->metas). Es vocabulario compartido, NO una
   medida de identidad narrativa.                                       */
static void ov_calcularCoherencia(struct OV_Entrevista *e)
{
    char recuerdos[OV_L_TEXTO] = "", modelos[OV_L_TEXTO] = "", habil[OV_L_TEXTO];
    char guion[OV_L_TEXTO], proyecto[OV_L_TEXTO], consejo[OV_L_TEXTO], metas[OV_L_TEXTO];
    double suma;
    int i;

    e->puentes[0] = '\0';
    for (i = 0; i < 3; i++) ov_anexar(recuerdos, sizeof recuerdos, e->recuerdo[i].escena);
    for (i = 0; i < e->nmodelos; i++) ov_anexar(modelos, sizeof modelos, e->modelo[i].admira);
    snprintf(habil,    sizeof habil,    "%s %s %s", e->matfav, e->libre, e->talento);
    snprintf(guion,    sizeof guion,    "%s %s", e->trama, e->parevida);
    snprintf(proyecto, sizeof proyecto, "%s %s", e->motivo, e->problema);
    snprintf(consejo,  sizeof consejo,  "%s %s", e->significa, e->momentos);
    snprintf(metas,    sizeof metas,    "%s %s", e->campos, e->paso);

    suma  = ov_similitud(recuerdos, modelos,  e->puentes, (int)sizeof e->puentes);
    suma += ov_similitud(modelos,   habil,    e->puentes, (int)sizeof e->puentes);
    suma += ov_similitud(guion,     proyecto, e->puentes, (int)sizeof e->puentes);
    suma += ov_similitud(consejo,   metas,    e->puentes, (int)sizeof e->puentes);
    e->coherencia = (int)(suma / 4.0 + 0.5);
}

/*=================== 5. F6: SEÑALES DE BIENESTAR ==================*/
/* Señales de carga emocional (se descartan si están negadas). */
static const char *const ov_CLAVES_RIESGO[] = {
    "ansied","miedo","presion","estres","deprim","fracas","perdid",
    "confund","triste","angust","agobi","abrum","no se que hacer",
    "me siento sol","estoy sol","culpa","no puedo","obligad",
    "tengo que ser","decepcion" };
/* Frases de atención PRIORITARIA (no se filtran por negación). */
static const char *const ov_CLAVES_URGENTE[] = {
    "suicid","quitarme la vida","acabar con mi vida","no quiero vivir",
    "no quiero seguir viviendo","quiero morir","quisiera morir",
    "hacerme dano","lastimarme","autolesion" };

/* ¿Hay una negación en las 3 palabras previas (dentro de la misma
   cláusula)? Ej.: "no tengo miedo" -> 1; "sin dudas, tengo miedo" -> 0. */
static int ov_precedidaPorNegacion(const char *texto, const char *pos)
{
    static const char *const NEG[] = { "no","ni","nunca","jamas","sin","tampoco" };
    const char *p = pos;
    int palabras = 0;

    while (p > texto && palabras < 3) {
        const char *fin;
        size_t len;
        while (p > texto && !isalpha((unsigned char)p[-1])) {
            if (strchr(".,;:!?", p[-1])) return 0;      /* límite de cláusula */
            p--;
        }
        fin = p;
        while (p > texto && isalpha((unsigned char)p[-1])) p--;
        len = (size_t)(fin - p);
        if (len == 0) break;
        for (size_t k = 0; k < sizeof NEG / sizeof NEG[0]; k++)
            if (strlen(NEG[k]) == len && strncmp(p, NEG[k], len) == 0) return 1;
        palabras++;
    }
    return 0;
}

/* ¿La clave aparece al menos una vez SIN estar negada? */
static int ov_claveAfirmada(const char *texto, const char *clave)
{
    const char *p = texto;
    int propiaNegacion = (strncmp(clave, "no ", 3) == 0);
    while ((p = ov_buscarDesde(texto, p, clave)) != NULL) {
        if (propiaNegacion || !ov_precedidaPorNegacion(texto, p)) return 1;
        p++;
    }
    return 0;
}

static void ov_detectarSenales(struct OV_Entrevista *e)
{
    char texto[8192] = "", norm[8192];
    size_t k;

    e->senalesLista[0] = '\0';
    e->nSenales = e->nUrgentes = 0;
    ov_anexar(texto, sizeof texto, e->motivo);
    ov_anexar(texto, sizeof texto, e->problema);
    ov_anexar(texto, sizeof texto, e->diferencia);
    ov_anexar(texto, sizeof texto, e->evita);
    ov_anexar(texto, sizeof texto, e->significa);
    ov_anexar(texto, sizeof texto, e->momentos);
    for (int i = 0; i < 3; i++) {
        ov_anexar(texto, sizeof texto, e->recuerdo[i].escena);
        ov_anexar(texto, sizeof texto, e->recuerdo[i].sentimiento);
    }
    for (int i = 0; i < e->nfrases; i++) ov_anexar(texto, sizeof texto, e->yo[i]);
    ov_normalizar(norm, texto, (int)sizeof norm);

    for (k = 0; k < sizeof ov_CLAVES_URGENTE / sizeof ov_CLAVES_URGENTE[0]; k++)
        if (ov_buscarDesde(norm, norm, ov_CLAVES_URGENTE[k])) {
            e->nUrgentes++;
            ov_agregarALista(e->senalesLista, (int)sizeof e->senalesLista,
                          ov_CLAVES_URGENTE[k]);
        }
    for (k = 0; k < sizeof ov_CLAVES_RIESGO / sizeof ov_CLAVES_RIESGO[0]; k++)
        if (ov_claveAfirmada(norm, ov_CLAVES_RIESGO[k])) {
            e->nSenales++;
            ov_agregarALista(e->senalesLista, (int)sizeof e->senalesLista,
                          ov_CLAVES_RIESGO[k]);
        }
}

/*=================== 6. ENTRADA POR BLOQUES =======================*/
static void ov_imprimirCabeceraBloque(int n, const char *titulo)
{
    printf("\n=====================================================\n");
    printf("  BLOQUE %d. %s\n", n, titulo);
    printf("=====================================================\n");
}

static void ov_fechaHoy(char *buf, int cap)
{
    time_t t = time(NULL);
    struct tm *tmv = localtime(&t);
    if (!tmv || strftime(buf, (size_t)cap, "%d/%m/%Y", tmv) == 0)
        snprintf(buf, (size_t)cap, "sin-fecha");
}

static void ov_fechaSistema(char *buf, int cap)
{
    time_t t = time(NULL);
    struct tm *tmv = localtime(&t);
    if (!tmv || strftime(buf, (size_t)cap, "%Y-%m-%d_%H%M%S", tmv) == 0)
        snprintf(buf, (size_t)cap, "sin-fecha");
}

static int ov_bloqueFamiliar(struct OV_Entrevista *e)
{
    int quiere;
    e->tieneFamilia = 0;
    OV_SI_NO("\n Hay un familiar o acompa ante presente que desee\n"
          "participar como socio de aprendizaje?", quiere);
    if (!quiere) return OV_B_OK;
    e->tieneFamilia = 1;
    OV_PREGUNTA(" Quien acompa a (madre, padre, tutor)? ", e->famQuien);
    OV_PREGUNTA(" Que fortalezas o talentos ve en el estudiante?\n> ", e->famFortaleza);
    OV_PREGUNTA(" A quien le preocupa hoy de su futuro?\n> ", e->famPreocupa);
    printf("(La percepcion familiar quedara registrada en el informe.)\n");
    return OV_B_OK;
}

static int ov_bloque1(struct OV_Entrevista *e)
{
    int acepta;
    ov_imprimirCabeceraBloque(1, "CONSENTIMIENTO Y DATOS GENERALES");
    OV_ENTERO("Edad (10-70): ", 10, 70, e->edad);

    printf("\nAVISO DE PRIVACIDAD: esta entrevista recoge datos personales y\n");
    printf("respuestas sobre su historia de vida. Se guardan SOLO en este\n");
    printf("equipo (informe de texto y registro CSV sin cifrar), para fines de\n");
    printf("orientacion, y se tratan segun la Ley 1581 de 2012. La participación\n");
    printf("es voluntaria y se puede retirar en cualquier momento.\n\n");
    OV_SI_NO(" El/la estudiante entiende y acepta participar (asentimiento)?", acepta);
    if (!acepta) return OV_B_SIN_CONSENTIMIENTO;
    e->consentimiento = 1;
    if (e->edad < 18) {
        OV_SI_NO("¿Cuenta con la autorizacion escrita de su acudiente?", acepta);
        if (!acepta) return OV_B_SIN_CONSENTIMIENTO;
        e->autorizacionAcudiente = 1;
    }

    OV_OBLIGATORIA("Nombre del estudiante: ", e->nombre);
    if (!ov_leerCodigo("Codigo del estudiante (no uses el documento): ",
                    e->codigo, (int)sizeof e->codigo)) return OV_B_EOF;
    OV_PREGUNTA("Grado/semestre: ", e->grado);
    OV_PREGUNTA("Institucion educativa: ", e->institucion);
    ov_fechaHoy(e->fecha, (int)sizeof e->fecha);
    printf("Fecha de aplicacion (tomada del sistema): %s\n", e->fecha);
    OV_OBLIGATORIA("Orientador(a) que aplica: ", e->orientador);
    OV_ENTERO("Modalidad (1=Individual 2=Grupal): ", 1, 2, e->modalidad);
    OV_PREGUNTA("Motivo de consulta:  que te trae hoy a este proceso de\n"
             "orientacion?  Que esperas resolver o aclarar?\n> ", e->motivo);

    if (e->edad < 18) {
        printf("\n- Perfil ADOLESCENTE activado: lenguaje simple,\n");
        printf("  verificacion cruzada y bloque familiar.\n");
    } else {
        printf("\n- Perfil ADULTO activado: lenguaje estandar del instrumento.\n");
    }
    printf("- Modalidad registrada: %s\n", e->modalidad == 1 ? "INDIVIDUAL" : "GRUPAL");
    return ov_bloqueFamiliar(e);
}

static int ov_bloque2(struct OV_Entrevista *e)
{
    ov_imprimirCabeceraBloque(2, "PERSONAJES QUE ADMIRABA");
    printf("Cuando eras pequeño(a),  a quien admirabas mucho?\n");
    printf("(familiar, profesor, deportista, artista, superheroe, serie, videojuego)\n");
    OV_ENTERO(" Cuántos modelos registrará (2 o 3)?: ", 2, 3, e->nmodelos);
    for (int i = 0; i < e->nmodelos; i++) {
        printf("Modelo %d -  a quien?: ", i + 1);
        if (!ov_leer(e->modelo[i].quien, (int)sizeof e->modelo[i].quien)) return OV_B_EOF;
        printf("  a quien admirabas de el/ella?: ");
        if (!ov_leer(e->modelo[i].admira, (int)sizeof e->modelo[i].admira)) return OV_B_EOF;
    }
    OV_PREGUNTA(" A quien te gustaria parecerte HOY y en que?:\n> ", e->parecido);
    OV_PREGUNTA(" En que se diferencian esos modelos de ti como eres ahora?:\n> ",
             e->diferencia);
    return OV_B_OK;
}

static int ov_bloque3(struct OV_Entrevista *e)
{
    ov_imprimirCabeceraBloque(3, "SERIES, CANALES O CUENTAS FAVORITAS");
    OV_PREGUNTA(" Que series, canales de YouTube, cuentas, podcast\n"
             "o videojuegos sigues con más frecuencia?\n> ", e->contenidos);
    OV_PREGUNTA(" Cual es tu favorito?: ", e->favorito);
    OV_PREGUNTA(" Que es lo que mas te atrae de el (tema, personas,\n"
             "formato, estetica)?:\n> ", e->atrae);
    OV_PREGUNTA(" Que tipo de contenido evitas o te aburre?:\n> ", e->evita);
    OV_PREGUNTA("Si crearas tu propio canal o cuenta,  de que trataria?:\n> ", e->propio);
    return OV_B_OK;
}

static int ov_bloque4(struct OV_Entrevista *e)
{
    ov_imprimirCabeceraBloque(4, "HISTORIA, LIBRO O PELICULA FAVORITA");
    OV_PREGUNTA(" Cual es tu historia, libro, pelicula o serie favorita?\n> ", e->historia);
    OV_PREGUNTA("En pocas frases,  qui pasa en esa historia? (resume la trama):\n> ",
             e->trama);
    OV_PREGUNTA(" Que le pasa al personaje principal al inicio, y como termina?:\n> ",
             e->iniciofin);
    OV_PREGUNTA(" Que parte de esa historia se parece a algo de tu propia vida?:\n> ",
             e->parevida);
    return OV_B_OK;
}

static int ov_bloque5(struct OV_Entrevista *e)
{
    ov_imprimirCabeceraBloque(5, "DICHO O LEMA FAVORITO");
    OV_PREGUNTA(" Que frase, dicho, refran o lema repites seguido o te gusta mucho?:\n> ",
             e->lema);
    OV_PREGUNTA(" Donde lo escuchaste o de donde lo sacaste?:\n> ", e->origen);
    OV_PREGUNTA("Si tuvieras que explicar a alguien que significa para ti,  que dirias?:\n> ",
             e->significa);
    OV_PREGUNTA(" En que momentos de tu vida te ha servido o podria servir?:\n> ",
             e->momentos);
    return OV_B_OK;
}

static int ov_bloque6(struct OV_Entrevista *e)
{
    ov_imprimirCabeceraBloque(6, "RECUERDOS MA S TEMPRANOS");
    printf("Cuenta 3 recuerdos de cuando eras muy peque o(a) (antes de\n");
    printf("los 15 a os), como escenas cortas. No importa si no son exactos.\n");
    for (int i = 0; i < 3; i++) {
        printf("\n-- Recuerdo %d --\n Que pasa? (escena breve):\n> ", i + 1);
        if (!ov_leer(e->recuerdo[i].escena, (int)sizeof e->recuerdo[i].escena))
            return OV_B_EOF;
        printf(" Que sentiste en ese momento?: ");
        if (!ov_leer(e->recuerdo[i].sentimiento, (int)sizeof e->recuerdo[i].sentimiento))
            return OV_B_EOF;
        printf("Titulo corto (como de pelicula): ");
        if (!ov_leer(e->recuerdo[i].titulo, (int)sizeof e->recuerdo[i].titulo))
            return OV_B_EOF;
    }
    return OV_B_OK;
}

static int ov_bloque7(struct OV_Entrevista *e)
{
    ov_imprimirCabeceraBloque(7, "MATERIAS Y ACTIVIDADES DE TIEMPO LIBRE");
    OV_PREGUNTA(" Cuales son tus materias favoritas y por que?:\n> ", e->matfav);
    OV_PREGUNTA(" Cuales te gustan menos o se te hacen dificiles y por que?:\n> ",
             e->matdif);
    OV_PREGUNTA("En tu tiempo libre,  en que actividades te involucras?\n> ", e->libre);
    OV_PREGUNTA(" En que actividad dicen otros que se te da bien o la haces distinto?:\n> ",
             e->talento);
    if (e->edad < 18) {
        OV_PREGUNTA("\n(Verificacion cruzada)  Que diria tu familia o un amigo\n"
                 "cercano sobre lo que mas te gusta hacer?\n> ", e->tercero);
    } else {
        e->tercero[0] = '\0';
    }
    return OV_B_OK;
}

/* Bloque 8: solo texto para el orientador; recibe e para que la tabla
   de bloques sea uniforme.                                            */
static int ov_bloque8(struct OV_Entrevista *e)
{
    (void)e;
    ov_imprimirCabeceraBloque(8, "GUIA DE INTERPRETACION (SOLO ORIENTADOR)");
    printf("Modelos a seguir    -> El YO IDEAL que intenta construir\n");
    printf("Contenidos fav.     -> Ambiente vocacional (temas RIASEC)\n");
    printf("Historia favorita   -> GUION DE VIDA: problema central y resolucion\n");
    printf("Lema/dicho          -> Consejo que se da a si mismo para avanzar\n");
    printf("Recuerdos tempranos -> PREOCUPACION CENTRAL de su narrativa\n");
    printf("Materias/t.libre    -> Habilidades y contextos de desempe o\n");
    printf("Busque COHERENCIA TEMATICA entre bloques, no la respuesta correcta.\n");
    return OV_B_OK;
}

static int ov_bloque9(struct OV_Entrevista *e)
{
    ov_imprimirCabeceraBloque(9, "CIERRE: CO-CONSTRUCCION DEL PROYECTO DE VIDA");
    printf("Releyendo juntos tus respuestas anteriores...\n\n");
    printf("1) Autorretrato: completa \"Yo soy alguien que...\"\n");
    OV_ENTERO("    Cuantas frases (3 a 5)?: ", 3, 5, e->nfrases);
    for (int i = 0; i < e->nfrases; i++) {
        printf("  Yo soy alguien que... %d: ", i + 1);
        if (!ov_leer(e->yo[i], (int)sizeof e->yo[i])) return OV_B_EOF;
    }
    OV_PREGUNTA("\n2)  Que reto de tu historia favorita se parece a algo que\n"
             "   quieres resolver en tu vida o futuro estudio/carrera?:\n> ",
             e->problema);
    OV_PREGUNTA("\n3)  Que 2 o 3 campos de estudio, programas u oficios\n"
             "   te gustaria explorar mas a fondo?:\n> ", e->campos);
    OV_PREGUNTA("\n4) Proximo paso concreto (en 2 semanas: hablar con alguien,\n"
             "   investigar, probar una actividad, visitar un lugar):\n> ", e->paso);
    return OV_B_OK;
}

/*=================== 7. RESULTADOS, INFORME Y REGISTRO ============*/
/* Una sola función imprime los resultados en consola o en archivo. */
static void ov_imprimirResultados(FILE *out, const struct OV_Entrevista *e)
{
    fprintf(out, "----- F1: TEMAS VOCACIONALES DETECTADOS (RIASEC) -----\n");
    fprintf(out, "  Conteo de palabras clave en respuestas libres. Es un INDICIO,\n");
    fprintf(out, "  no una medida de intereses: contrastelo con un instrumento validado.\n");
    if (!e->hayPerfil) {
        fprintf(out, "  Sin temas detectados: las respuestas no contienen palabras clave\n");
        fprintf(out, "  del diccionario. Apoyese en la conversacion con el estudiante.\n");
    } else {
        for (int i = 0; i < OV_N_RIASEC; i++) {
            fprintf(out, "  %c %s: %d coincidencia(s), %d%%\n", ov_letraArea(i),
                    ov_NOMBRE_RIASEC[i], e->riasec[i], e->pct[i]);
            if (e->disparadores[i][0])
                fprintf(out, "      palabras: %s\n", e->disparadores[i]);
        }
        fprintf(out, "  >> Temas con mas coincidencias: %c - %c - %c\n",
                ov_letraArea(e->top[0]), ov_letraArea(e->top[1]), ov_letraArea(e->top[2]));
        if (e->totalCoinc < OV_MIN_COINCID)
            fprintf(out, "  (Solo %d coincidencia(s) en total: interprete con mucha cautela.)\n",
                    e->totalCoinc);
    }

    fprintf(out, "\n----- F2: COINCIDENCIA DE VOCABULARIO ENTRE BLOQUES -----\n");
    fprintf(out, "  Indice: %d%%  ", e->coherencia);
    if      (e->coherencia < OV_COH_BAJA)  fprintf(out, "(baja)\n");
    else if (e->coherencia < OV_COH_MEDIA) fprintf(out, "(media)\n");
    else                                fprintf(out, "(alta)\n");
    fprintf(out, "  Mide palabras compartidas entre respuestas; NO mide identidad ni\n");
    fprintf(out, "  madurez vocacional (umbrales heurísticos, sin validar).\n");
    fprintf(out, "  Palabras puente: %s\n", e->puentes[0] ? e->puentes : "(no detectadas)");

    fprintf(out, "\n----- F6: SE ALES DE BIENESTAR -----\n");
    if (e->nUrgentes > 0) {
        fprintf(out, "  *** ATENCION PRIORITARIA: se detectaron frases de posible riesgo ***\n");
        fprintf(out, "  Hable HOY con el estudiante, de forma privada, y active la ruta de\n");
        fprintf(out, "  atención de su institucion (orientacion escolar / psicologia /\n");
        fprintf(out, "  salud mental) antes de que se retire. No lo deje solo(a).\n");
    }
    if (e->nSenales > 0)
        fprintf(out, "  Se ales de carga emocional: %d. Revuelas en contexto: el programa\n"
                     "  no distingue ironia ni relatos ajenos.\n", e->nSenales);
    if (e->nUrgentes > 0 || e->nSenales > 0)
        fprintf(out, "  Palabras detectadas: %s\n  (Tamizaje de apoyo, NO diagnostico.)\n",
                e->senalesLista);
    else
        fprintf(out, "  Sin señales automaticas. Esto NO descarta malestar: el tamizaje\n"
                     "  solo lee palabras.\n");
}

static void ov_seccionEncabezado(FILE *f, const struct OV_Entrevista *e)
{
    char hoy[32];
    ov_fechaSistema(hoy, (int)sizeof hoy);
    fprintf(f, "=====================================================\n");
    fprintf(f, "  %s v%s - INFORME DE ORIENTACION VOCACIONAL\n", OV_APP_NOMBRE, OV_APP_VERSION);
    fprintf(f, "=====================================================\n");
    fprintf(f, "Generado     : %s\n", hoy);
    fprintf(f, "Estudiante   : %s  (codigo %s)\n", e->nombre, e->codigo);
    fprintf(f, "Edad         : %d  |  Grado: %s\n", e->edad, e->grado);
    fprintf(f, "Institucion  : %s\n", e->institucion);
    fprintf(f, "Fecha aplica : %s\n", e->fecha);
    fprintf(f, "Orientador   : %s\n", e->orientador);
    fprintf(f, "Modalidad    : %s\n", e->modalidad == 1 ? "Individual" : "Grupal");
    fprintf(f, "Consentimiento: asentimiento %s%s\n",
            e->consentimiento ? "registrado" : "NO registrado",
            e->edad < 18 ? (e->autorizacionAcudiente ? ", acudiente autoriza"
                                                      : ", SIN autorizacion") : "");
    fprintf(f, "Motivo       : %s\n\n", e->motivo);
}

static void ov_seccionFamilia(FILE *f, const struct OV_Entrevista *e)
{
    fprintf(f, "----- BLOQUE FAMILIAR -----\n");
    if (e->tieneFamilia) {
        fprintf(f, "  Acompa ante: %s\n", e->famQuien);
        fprintf(f, "  Fortalezas percibidas: %s\n", e->famFortaleza);
        fprintf(f, "  Preocupacion familiar: %s\n", e->famPreocupa);
    } else {
        fprintf(f, "  Sin acompa ante registrado.\n");
    }
    if (e->tercero[0])
        fprintf(f, "  Verificacion cruzada (adolescente): %s\n", e->tercero);
    fprintf(f, "\n");
}

static void ov_seccionTranscripcion(FILE *f, const struct OV_Entrevista *e)
{
    fprintf(f, "----- TRANSCRIPCION DE LA ENTREVISTA -----\n");
    for (int i = 0; i < e->nmodelos; i++)
        fprintf(f, "[2] Modelo %d: %s | Admiraba: %s\n", i + 1,
                e->modelo[i].quien, e->modelo[i].admira);
    fprintf(f, "    Parecerse hoy: %s\n", e->parecido);
    fprintf(f, "    Diferencias  : %s\n", e->diferencia);
    fprintf(f, "[3] Contenidos: %s\n", e->contenidos);
    fprintf(f, "    Favorito: %s | Atrae: %s\n", e->favorito, e->atrae);
    fprintf(f, "    Evita: %s | Su canal: %s\n", e->evita, e->propio);
    fprintf(f, "[4] Historia: %s\n", e->historia);
    fprintf(f, "    Trama: %s\n", e->trama);
    fprintf(f, "    Inicio/fin: %s\n", e->iniciofin);
    fprintf(f, "    Parecido a su vida: %s\n", e->parevida);
    fprintf(f, "[5] Lema: %s | Origen: %s\n", e->lema, e->origen);
    fprintf(f, "    Significado: %s\n", e->significa);
    fprintf(f, "    Momentos: %s\n", e->momentos);
    for (int i = 0; i < 3; i++)
        fprintf(f, "[6] Recuerdo %d \"%s\": %s (sintió: %s)\n", i + 1,
                e->recuerdo[i].titulo, e->recuerdo[i].escena,
                e->recuerdo[i].sentimiento);
    fprintf(f, "[7] Materias fav: %s\n", e->matfav);
    fprintf(f, "    Dificiles: %s\n", e->matdif);
    fprintf(f, "    Tiempo libre: %s | Se le da bien: %s\n", e->libre, e->talento);
    fprintf(f, "[9] Yo soy alguien que:\n");
    for (int i = 0; i < e->nfrases; i++)
        fprintf(f, "    %d) %s\n", i + 1, e->yo[i]);
    fprintf(f, "    Reto a resolver: %s\n", e->problema);
    fprintf(f, "    Campos a explorar: %s\n", e->campos);
    fprintf(f, "    Proximo paso: %s\n\n", e->paso);
}

static void ov_seccionHipotesis(FILE *f, const struct OV_Entrevista *e)
{
    fprintf(f, "----- HIPOTESIS INTERPRETATIVAS PARA EL ORIENTADOR -----\n");
    if (e->hayPerfil)
        fprintf(f, "  * El tema %c es el de mas coincidencias: explore ambientes %s.\n",
                ov_letraArea(e->top[0]), ov_NOMBRE_RIASEC[e->top[0]]);
    else
        fprintf(f, "  * No hubo temas detectados; explore los intereses conversando.\n");
    fprintf(f, "  * El software mide palabras compartidas; usted interpreta el sentido.\n");
    fprintf(f, "  * Valide el proximo paso comprometido: %s\n", e->paso);
    fprintf(f, "  * Este informe es un APOYO con supervisión humana; no sustituye\n");
    fprintf(f, "    el juicio profesional ni diagnostica.\n");
    fprintf(f, "\nFirma de co-construccion: este proyecto fue construido JUNTO\n");
    fprintf(f, "con el estudiante y refleja su propia voz.\n");
    fprintf(f, "Estudiante: %s  |  Orientador(a): %s\n", e->nombre, e->orientador);
}

/* Arma "informe_<codigo>_<fecha>.txt" con caracteres seguros. */
static void ov_construirRutaInforme(const struct OV_Entrevista *e, char *ruta, int cap)
{
    char cod[OV_L_CODIGO], stamp[32];
    size_t i;
    for (i = 0; e->codigo[i] && i < sizeof cod - 1; i++)
        cod[i] = isalnum((unsigned char)e->codigo[i]) ? e->codigo[i] : '_';
    cod[i] = '\0';
    if (cod[0] == '\0') strcpy(cod, "estudiante");
    ov_fechaSistema(stamp, (int)sizeof stamp);
    snprintf(ruta, (size_t)cap, "informe_%s_%s.txt", cod, stamp);
}

static int ov_escribirInforme(const struct OV_Entrevista *e, const char *ruta)
{
    int ok;
    FILE *f = fopen(ruta, "w");
    if (!f) { printf("(No se pudo crear el informe: %s)\n", ruta); return 0; }
    ov_seccionEncabezado(f, e);
    ov_imprimirResultados(f, e);
    fprintf(f, "\n");
    ov_seccionFamilia(f, e);
    ov_seccionTranscripcion(f, e);
    ov_seccionHipotesis(f, e);
    ok = !ferror(f);
    if (fclose(f) != 0) ok = 0;
    if (ok) printf("\n[OK] Informe guardado en: %s\n", ruta);
    else    printf("\n[ERROR] No se pudo escribir completo el informe: %s\n", ruta);
    return ok;
}

/* CSV: ';' y saltos pasan a ','; se neutralizan fórmulas de hoja de
   cálculo (=, +, -, @ al inicio) anteponiendo un apóstrofo.          */
static void ov_limpiarCSV(char *dst, const char *src, int cap)
{
    int i, j = 0;
    if (src[0] && strchr("=+-@", src[0]) && j < cap - 1) dst[j++] = '\'';
    for (i = 0; src[i] && j < cap - 1; i++) {
        if (src[i] == ';' || src[i] == '\n' || src[i] == '\r') dst[j++] = ',';
        else dst[j++] = src[i];
    }
    dst[j] = '\0';
}

static int ov_archivoVacioOInexistente(const char *ruta)
{
    long tam;
    FILE *f = fopen(ruta, "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    tam = ftell(f);
    fclose(f);
    return tam <= 0;
}

static int ov_actualizarRegistro(const struct OV_Entrevista *e)
{
    char cod[OV_L_CODIGO], camposL[OV_L_MEDIO + 2], pasoL[OV_L_MEDIO + 2], top[OV_N_TOP + 1];
    int  nuevo = ov_archivoVacioOInexistente(OV_ARCH_REGISTRO), ok;
    FILE *f = fopen(OV_ARCH_REGISTRO, "a");

    if (!f) { printf("(Aviso: no se pudo abrir %s)\n", OV_ARCH_REGISTRO); return 0; }
    ov_limpiarCSV(cod,     e->codigo, (int)sizeof cod);
    ov_limpiarCSV(camposL, e->campos, (int)sizeof camposL);
    ov_limpiarCSV(pasoL,   e->paso,   (int)sizeof pasoL);
    ov_textoTop(e, top);
    if (nuevo) fprintf(f, "%s\n", OV_ENCABEZADO_CSV);
    fprintf(f, "%s;%s;%d;%s;%d;%d;%d;%d;%d;%d;%d;%d;%d;%s;%s\n",
            e->fecha, cod, e->edad, top,
            e->pct[0], e->pct[1], e->pct[2], e->pct[3], e->pct[4], e->pct[5],
            e->coherencia, e->nSenales, e->nUrgentes, camposL, pasoL);
    ok = !ferror(f);
    if (fclose(f) != 0) ok = 0;
    if (ok) printf("[OK] Sesion registrada en %s (expediente longitudinal)\n", OV_ARCH_REGISTRO);
    else    printf("[ERROR] No se pudo escribir el registro en %s\n", OV_ARCH_REGISTRO);
    return ok;
}

/*---- lectura del CSV (sin strtok: conserva los campos vacíos) ----*/
struct OV_Registro {
    char fecha[OV_L_FECHA], codigo[OV_L_CODIGO], areas[OV_N_TOP + 1];
    int  edad, pct[OV_N_RIASEC], coh, senales, urgentes;
    char campos[OV_L_MEDIO], paso[OV_L_MEDIO];
};

/* Divide 'linea' en sitio por ';'. Devuelve el número de campos. */
static int ov_dividirCampos(char *linea, char *campos[], int max)
{
    int n = 0;
    char *p = linea;
    while (n < max) {
        campos[n++] = p;
        p = strchr(p, ';');
        if (!p) break;
        *p++ = '\0';
    }
    return n;
}

static int ov_aEntero(const char *s, int *out)
{
    char *fin;
    long v;
    errno = 0;
    v = strtol(s, &fin, 10);
    if (fin == s || *fin != '\0' || errno == ERANGE) return 0;
    *out = (int)v;
    return 1;
}

static int ov_parsearRegistro(char *linea, struct OV_Registro *r)
{
    char *c[OV_N_CAMPOS_CSV + 1];
    int i;
    linea[strcspn(linea, "\r\n")] = '\0';
    if (ov_dividirCampos(linea, c, OV_N_CAMPOS_CSV + 1) != OV_N_CAMPOS_CSV) return 0;
    if (!ov_aEntero(c[2], &r->edad) || !ov_aEntero(c[10], &r->coh) ||
        !ov_aEntero(c[11], &r->senales) || !ov_aEntero(c[12], &r->urgentes)) return 0;
    for (i = 0; i < OV_N_RIASEC; i++)
        if (!ov_aEntero(c[4 + i], &r->pct[i])) return 0;
    snprintf(r->fecha,  sizeof r->fecha,  "%s", c[0]);
    snprintf(r->codigo, sizeof r->codigo, "%s", c[1]);
    snprintf(r->areas,  sizeof r->areas,  "%s", c[3]);
    snprintf(r->campos, sizeof r->campos, "%s", c[13]);
    snprintf(r->paso,   sizeof r->paso,   "%s", c[14]);
    return 1;
}

/* Siguiente registro válido (salta encabezado y líneas dañadas). */
static int ov_leerRegistro(FILE *f, struct OV_Registro *r)
{
    char linea[2 * OV_L_MEDIO + 256];
    while (fgets(linea, (int)sizeof linea, f)) {
        if (!strchr(linea, '\n') && !feof(f)) {            /* línea demasiado larga */
            int c;
            while ((c = fgetc(f)) != '\n' && c != EOF) ;
            continue;
        }
        if (strncmp(linea, "fecha;", 6) == 0) continue;
        if (ov_parsearRegistro(linea, r)) return 1;
    }
    return 0;
}

static int ov_mismoCodigo(const char *a, const char *b)
{
    char na[OV_L_CODIGO], nb[OV_L_CODIGO];
    ov_normalizar(na, a, (int)sizeof na);
    ov_normalizar(nb, b, (int)sizeof nb);
    return strcmp(na, nb) == 0;
}

/* Compara esta sesión con las previas del mismo CÓDIGO de estudiante. */
static void ov_mostrarSeguimiento(const struct OV_Entrevista *e)
{
    struct OV_Registro r;
    int encontradas = 0;
    char top[OV_N_TOP + 1];
    FILE *f = fopen(OV_ARCH_REGISTRO, "r");

    printf("\n----- SEGUIMIENTO LONGITUDINAL -----\n");
    if (f) {
        while (ov_leerRegistro(f, &r))
            if (ov_mismoCodigo(r.codigo, e->codigo)) {
                encontradas++;
                printf("  Sesion previa [%s] temas %s | coincidencia lexica %d%%\n",
                       r.fecha, r.areas, r.coh);
                printf("    Campos que exploraba: %s\n",
                       r.campos[0] ? r.campos : "(sin dato)");
            }
        fclose(f);
    }
    if (encontradas == 0) {
        printf("  Primera sesion registrada: se crea el expediente del estudiante.\n");
        return;
    }
    ov_textoTop(e, top);
    printf("  Compare arriba el perfil previo con el actual (%s, coincidencia %d%%)\n"
           "  y converse el avance del proximo paso comprometido.\n", top, e->coherencia);
}

/*=================== 8. F5: MENÚ DEL ORIENTADOR ===================*/
static void ov_estadisticasGrupo(void)
{
    struct OV_Registro r;
    int total = 0, sumaCoh = 0, conSenales = 0, conUrgentes = 0, sinPerfil = 0;
    int dist[OV_N_RIASEC] = {0}, mejor = -1;
    FILE *f = fopen(OV_ARCH_REGISTRO, "r");

    printf("\n=====================================================\n");
    printf("  MENU DEL ORIENTADOR - ESTADISTICAS GRUPALES\n");
    printf("=====================================================\n");
    if (!f) {
        printf("Aun no existe %s. Realice primero una entrevista.\n", OV_ARCH_REGISTRO);
        return;
    }
    while (ov_leerRegistro(f, &r)) {
        total++;
        sumaCoh += r.coh;
        if (r.senales > 0) conSenales++;
        if (r.urgentes > 0) conUrgentes++;
        if (r.areas[0] == '-') sinPerfil++;
        for (int i = 0; i < OV_N_RIASEC; i++)
            if (r.areas[0] == ov_RIASEC_LETRAS[i]) dist[i]++;
    }
    fclose(f);
    if (total == 0) { printf("El registro esta vacio.\n"); return; }

    printf("Sesiones registradas            : %d\n", total);
    printf("Coincidencia lexica media       : %d%%\n", sumaCoh / total);
    printf("Sesiones con se ales            : %d\n", conSenales);
    printf("Sesiones con atencion prioritaria: %d (revisar primero)\n", conUrgentes);
    printf("Sesiones sin temas detectados   : %d\n", sinPerfil);
    printf("\nTema dominante por sesion:\n");
    for (int i = 0; i < OV_N_RIASEC; i++) {
        int barra = dist[i] * 30 / total;
        printf("  %c  %3d sesiones ", ov_letraArea(i), dist[i]);
        for (int j = 0; j < barra; j++) putchar('#');
        putchar('\n');
        if (mejor < 0 || dist[i] > dist[mejor]) mejor = i;
    }
    if (dist[mejor] > 0)
        printf("\nTema mas frecuente: %c - %s\n", ov_letraArea(mejor), ov_NOMBRE_RIASEC[mejor]);
    printf("Uso sugerido: planear charlas y visitas segun el perfil colectivo\n");
    printf("y atender primero los casos con se ales.\n");
}

/*=================== 9. AUTOGUARDADO ==============================*/
struct OV_CabeceraAutosave {
    char     magic[8];
    uint32_t version, tam, hash;
    int      siguiente;
};
#define OV_AUTOSAVE_MAGIC   "OVIDA+AS"
#define OV_AUTOSAVE_VERSION 21u

static uint32_t ov_hashFNV(const void *datos, size_t n)
{
    const unsigned char *p = datos;
    uint32_t h = 2166136261u;
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}

/* Escribe en un temporal y lo renombra: nunca deja el archivo a medias. */
static int ov_autoguardar(const struct OV_Entrevista *e, int siguienteBloque)
{
    struct OV_CabeceraAutosave h;
    FILE *f = fopen(OV_ARCH_AUTOSAVE_TMP, "wb");
    int ok;
    if (!f) return 0;
    memset(&h, 0, sizeof h);
    memcpy(h.magic, OV_AUTOSAVE_MAGIC, sizeof h.magic);
    h.version   = OV_AUTOSAVE_VERSION;
    h.tam       = (uint32_t)sizeof *e;
    h.hash      = ov_hashFNV(e, sizeof *e);
    h.siguiente = siguienteBloque;
    ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(e, sizeof *e, 1, f) == 1;
    if (fclose(f) != 0) ok = 0;
    if (!ok) { remove(OV_ARCH_AUTOSAVE_TMP); return 0; }
    remove(OV_ARCH_AUTOSAVE);                 /* en Windows rename no sobrescribe */
    return rename(OV_ARCH_AUTOSAVE_TMP, OV_ARCH_AUTOSAVE) == 0;
}

/* Devuelve el siguiente bloque pendiente (2..N_BLOQUES) o -1 si el
   archivo no existe o no es confiable. Solo copia a *dst si es válido. */
static int ov_recuperarAutosave(struct OV_Entrevista *dst)
{
    struct OV_CabeceraAutosave h;
    struct OV_Entrevista tmp;
    FILE *f = fopen(OV_ARCH_AUTOSAVE, "rb");
    int ok;
    if (!f) return -1;
    ok = fread(&h, sizeof h, 1, f) == 1 && fread(&tmp, sizeof tmp, 1, f) == 1;
    fclose(f);
    if (!ok) return -1;
    if (memcmp(h.magic, OV_AUTOSAVE_MAGIC, sizeof h.magic) != 0 ||
        h.version != OV_AUTOSAVE_VERSION || h.tam != (uint32_t)sizeof tmp ||
        h.hash != ov_hashFNV(&tmp, sizeof tmp) ||
        h.siguiente < 2 || h.siguiente > OV_N_BLOQUES || !tmp.consentimiento)
        return -1;
    *dst = tmp;
    return h.siguiente;
}

/*=================== 10. FLUJO PRINCIPAL DE LA ENTREVISTA =========*/
typedef int (*OV_FuncionBloque)(struct OV_Entrevista *);
static const OV_FuncionBloque ov_BLOQUES[OV_N_BLOQUES] = {
    ov_bloque1, ov_bloque2, ov_bloque3, ov_bloque4, ov_bloque5,
    ov_bloque6, ov_bloque7, ov_bloque8, ov_bloque9 };

/* Ejecuta los bloques desde 'desde'; autoguarda tras cada uno. */
static int ov_aplicarBloques(struct OV_Entrevista *e, int desde)
{
    int avisado = 0;
    for (int b = desde; b <= OV_N_BLOQUES; b++) {
        int st = ov_BLOQUES[b - 1](e);
        if (st != OV_B_OK) return st;
        if (b < OV_N_BLOQUES && !ov_autoguardar(e, b + 1) && !avisado) {
            printf("  (Aviso: no se pudo escribir el autoguardado.)\n");
            avisado = 1;
        }
    }
    return OV_B_OK;
}

static void ov_calcularResultados(struct OV_Entrevista *e)
{
    ov_calcularRIASEC(e);
    ov_calcularCoherencia(e);
    ov_detectarSenales(e);
}

static void ov_imprimirResultadosPantalla(const struct OV_Entrevista *e)
{
    printf("\n#########################################################\n");
    printf("#       RESULTADOS AUTOMATICOS DE %s v%s\n", OV_APP_NOMBRE, OV_APP_VERSION);
    printf("#########################################################\n\n");
    ov_imprimirResultados(stdout, e);
    printf("\n----- FIRMA DE CO-CONSTRUCCION -----\n");
    printf("Este proyecto de vida fue construido JUNTO con el estudiante\n");
    printf("y refleja su propia voz, no una decision impuesta.\n");
    printf("Estudiante   : %s (código %s)\n", e->nombre, e->codigo);
    printf("Orientador(a): %s\n", e->orientador);
    printf("Fecha        : %s\n", e->fecha);
}

/* Devuelve B_OK, B_EOF o B_SIN_CONSENTIMIENTO. */
static int ov_ejecutarEntrevista(struct OV_Entrevista *e, int desdeBloque)
{
    char ruta[160];
    int st = ov_aplicarBloques(e, desdeBloque);

    if (st == OV_B_EOF) {
        printf("\n(Aviso: la entrada termino antes de tiempo. Se conserva el\n");
        printf(" autoguardado hasta el ultimo bloque completo; el bloque en curso\n");
        printf(" no se guarda.)\n");
        return OV_B_EOF;
    }
    if (st == OV_B_SIN_CONSENTIMIENTO) {
        printf("\nSin consentimiento no se registra ningun dato. Entrevista cancelada.\n");
        memset(e, 0, sizeof *e);
        remove(OV_ARCH_AUTOSAVE);
        return OV_B_SIN_CONSENTIMIENTO;
    }
    ov_calcularResultados(e);
    ov_imprimirResultadosPantalla(e);
    ov_mostrarSeguimiento(e);
    ov_construirRutaInforme(e, ruta, (int)sizeof ruta);
    ov_escribirInforme(e, ruta);
    ov_actualizarRegistro(e);
    remove(OV_ARCH_AUTOSAVE);          /* sesión completa: borra datos temporales */
    return OV_B_OK;
}

/*=================== 11. MAIN =====================================*/
/* Menú del orientador: la clave viene del entorno, no del código. */
static void ov_menuOrientador(void)
{
    const char *clave = getenv(OV_ENV_CLAVE);
    char intento[32];

    if (!clave || !*clave) {
        printf("El menu del orientador esta desactivado: defina la variable de\n");
        printf("entorno %s con una clave antes de iniciar el programa.\n", OV_ENV_CLAVE);
        return;
    }
    for (int n = 0; n < 3; n++) {
        if (!ov_preguntar("Clave del orientador: ", intento, (int)sizeof intento)) return;
        if (strcmp(intento, clave) == 0) { ov_estadisticasGrupo(); return; }
        printf("Clave incorrecta.\n");
    }
    printf("Demasiados intentos.\n");
}

static int ov_entrevistaNueva(void)
{
    struct OV_Entrevista e;
    int pend, recuperar = 0;

    memset(&e, 0, sizeof e);
    pend = ov_recuperarAutosave(&e);
    if (pend >= 2) {
        printf("\n[Autoguardado] Hay una sesion incompleta (codigo %s, bloque %d).\n",
               e.codigo, pend);
        if (!ov_leerSiNo(" Desea recuperarla y continuar?", &recuperar)) return OV_B_EOF;
        if (!recuperar) {
            remove(OV_ARCH_AUTOSAVE);
            memset(&e, 0, sizeof e);          /* sin datos de otra persona */
        }
    }
    if (recuperar) {
        printf("Continuando en el bloque %d...\n", pend);
        return ov_ejecutarEntrevista(&e, pend);
    }
    return ov_ejecutarEntrevista(&e, 1);
}

void ov_ejecutar(void)
{
    int seguir = 1;

    printf("#########################################################\n");
    printf("#   %s v%s - Orientacion vocacional narrativa\n", OV_APP_NOMBRE, OV_APP_VERSION);
    printf("#   Instrumento evolucionado desde vivastrabajo.c\n");
    printf("#########################################################\n");

    while (seguir) {
        int opcion;
        if (!ov_leerEntero("\nMENU PRINCIPAL\n"
                        "  1) Nueva entrevista de orientacion\n"
                        "  2) Menu del orientador (estadísticas grupales)\n"
                        "  3) Volver al menu principal\n"
                        "Opcion: ", 1, 3, &opcion)) break;

        if (opcion == 2) {
            ov_menuOrientador();
        } else if (opcion == 1) {
            int otra;
            if (ov_entrevistaNueva() == OV_B_EOF) break;
            if (!ov_leerSiNo("\n¿Desea realizar otra gestión?", &otra) || !otra)
                seguir = 0;
        } else {
            seguir = 0;
        }
    }

    printf("\n#########################################################\n");
    printf("#   GRACIAS POR USAR %s v%s\n", OV_APP_NOMBRE, OV_APP_VERSION);
    printf("#   Recuerde: la orientacion es un proceso con supervision\n");
    printf("#   humana; esta aplicación es un apoyo, no un sustituto.\n");
    printf("#########################################################\n");
}


/* ========================================================================== */
/* MÓDULO 3: ORIENTAVIDA 2.1 - LIFE DESIGN (prefijo la_ / LA_)                */
/* ========================================================================== */

#define LA_VERSION        "2.1"
#define LA_MAX            600    /* longitud máxima de respuestas narrativas   */
#define LA_MAXLIN         1024   /* línea máxima de entrada / de archivo       */
#define LA_N_AREAS        6      /* áreas vocacionales (modelo RIASEC)         */
#define LA_N_CAAS         8      /* ítems de la mini-escala de adaptabilidad   */
#define LA_N_CDDQ         10     /* ítems de la mini-escala de dificultades    */
#define LA_N_CANALES      16     /* canales de evidencia del motor             */
#define LA_MAXTOK         200    /* palabras analizadas por respuesta          */
#define LA_LONTOK         24     /* longitud máxima de una palabra             */
#define LA_N_CAMPOS       24     /* columnas de una fila del historial         */
#define LA_MAX_REGISTROS  200    /* sesiones por estudiante que se cargan      */
#define LA_UMBRAL_CAMBIO  0.15   /* cambio mínimo para hablar de tendencia     */
#define LA_SATURACION     3      /* coincidencias a partir de las cuales un
                                 canal alcanza su peso completo             */

/* ------------------------------------------------------------------ */
/* 1. MODELOS DE DATOS                                                 */
/* ------------------------------------------------------------------ */

/* Respuesta tokenizada: palabras normalizadas y marca de "inicio de
   cláusula" (tras puntuación), usada para acotar el alcance de las negaciones. */
typedef struct {
    char          t[LA_MAXTOK][LA_LONTOK];
    unsigned char corte[LA_MAXTOK];
    int           n;
} LA_Tokens;

/* Canal de evidencia: una respuesta con su peso en el motor híbrido. */
typedef struct {
    char        titulo[48];
    const char *texto;
    double      peso;
    LA_Tokens      tok;
} LA_Canal;

typedef struct {
    LA_Canal canales[LA_N_CANALES];
    int   n;
} LA_Motor;

/* Área vocacional RIASEC. Claves sin acentos, en minúsculas, comparadas
   por INICIO de palabra. Si la clave termina en '$' debe ser la palabra
   completa (admite plural con "s"). */
typedef struct {
    const char *nombre;
    const char *desc;
    const char *claves[40];
} LA_AreaVocacional;

/* Sesión en memoria: entrevista completa. NUNCA se guarda completa. */
typedef struct {
    char nombre[64], grado[40], institucion[80], fecha[32];
    char orientador[64], modalidad[24], motivo[192];
    int  edad;
    /* contexto de equidad (opcional; jamás entra al motor) */
    char genero[24], discapacidad[64], zona[16];
    /* núcleo narrativo Life Design */
    char modelos[LA_MAX], cualidades[LA_MAX];
    char contenidos[LA_MAX], favorito[LA_MAX], canal[LA_MAX];
    char historia[LA_MAX], trama[LA_MAX], relacion[LA_MAX];
    char lema[LA_MAX], significado[LA_MAX];
    char recuerdos[3][LA_MAX], sentimientos[3][LA_MAX], titulos[3][48];
    char materiasFav[LA_MAX], materiasDif[LA_MAX], tiempoLibre[LA_MAX], habilidades[LA_MAX];
    char autorretrato[LA_MAX], problema[LA_MAX], campos[LA_MAX], proximoPaso[LA_MAX];
    /* mini-CAAS exploratoria: 4 dimensiones + total */
    double caas[4], caasTotal;
    /* mini-CDDQ exploratoria: 3 conglomerados + total */
    double cddq[3], cddqTotal;
    /* motor híbrido */
    double areas[LA_N_AREAS];
    int    ranking[LA_N_AREAS];
    int    evidenciaTotal, negadasTotal;
    char   fechaSistema[24];
} LA_Sesion;

/* Registro persistente: solo resultados numéricos (minimización de datos). */
typedef struct {
    char   idSesion[40], idEstudiante[32], fecha[24], grado[40];
    int    edad, consentimiento;
    double caas[4], caasTotal;
    double cddq[3], cddqTotal;
    double areas[LA_N_AREAS];
    int    top[3];            /* índices de área; -1 = sin evidencia */
} LA_Registro;

/* ------------------------------------------------------------------ */
/* 2. TABLAS DE REFERENCIA                                             */
/* ------------------------------------------------------------------ */

static const LA_AreaVocacional la_AREAS[LA_N_AREAS] = {
 { "Realista (hacer)",
   "trabajar con herramientas, máquinas, deportes y al aire libre",
   { "deport","futbol","baloncest","voleibol","voleybol","natacion","gimnasi",
     "atletism","ciclism","marcial","taller","mecanic","reparar","constru",
     "herramient","electric","agricult","granja","animal","militar","policia",
     "bombero","cocin","planta","moto$","carro","auto$","manualidad","pesca",
     "escalad","montan","campin","jardin", NULL } },
 { "Investigativo (pensar)",
   "investigar, experimentar, programar y resolver problemas complejos",
   { "ciencia","matematic","fisic","quimic","biolog","geolog","astronom",
     "experiment","investig","laboratorio","leer","lectura","libro","bibliotec",
     "comput","programar","programacion","programador","codigo","robot","ia$",
     "medic","resolver","acertij","ajedrez","tecnolog","ingenier","algoritm",
     "dato$","microscop","documental","analiz","curios", NULL } },
 { "Artístico (crear)",
   "expresarse con imágenes, música, palabras, cine y diseño",
   { "arte$","artist","dibuj","pint","music","guitarr","piano$","cantar","canto$",
     "cantante","bail","danza","fotograf","diseno","cine$","escrib","cuento",
     "poema","poesia","novela","teatro","actor","actriz","actuar","actuacion",
     "creativ","moda$","youtube","videojuego","anime$","manga$","editar",
     "edicion","comic","historieta","escultur","artesan","decor", NULL } },
 { "Social (ayudar)",
   "acompañar, enseñar, cuidar y mejorar el bienestar de las personas",
   { "ayud","ensen","nino","comunidad","voluntari","enfermer","salud","hospital",
     "psicolog","orient","escuch","amig","compart","cooper","docente","profesor",
     "maestr","monitoria","campamento","cuidar","abuel","inclusi","migrante",
     "mediador","apoy","acompan", NULL } },
 { "Emprendedor (liderar)",
   "iniciar proyectos, persuadir, vender y liderar equipos",
   { "vend","negocio","emprend","empresa","lider","president","dinero$",
     "marketing","influencer","debat","convenc","politic","abogad","gestion",
     "evento","competi","campeon","concurso","cliente","publicidad","financ",
     "negociar","innovac", NULL } },
 { "Convencional (organizar)",
   "ordenar información, planificar y trabajar con datos y reglas claras",
   { "organiz","orden$","ordenar","ordenad","planific","numero","contar$","contab",
     "administ","excel$","archiv","lista$","calendario","agenda","detall",
     "metodic","regla$","etiquet","coleccion","album","horario","puntual",
     "estadistic","categori","inventario","ahorr","presupuesto","rutina",
     "registr","tabla$", NULL } }
};

static const char *la_ITEMS_CAAS[LA_N_CAAS] = {
 "1. Dedico tiempo a pensar en cómo será mi futuro laboral.",
 "2. Tengo claros los pasos que debo dar para construir mi proyecto de vida.",
 "3. Cuando algo se complica, busco maneras nuevas de resolverlo.",
 "4. Siento que mis decisiones de hoy influyen en mi futuro.",
 "5. Me gusta averiguar como son las carreras u oficios que me llaman la atencion.",
 "6. Pregunto a otras personas sobre sus trabajos y sus experiencias.",
 "7. Confio en que podra superar los obstaculos de mi proyecto de vida.",
 "8. Puedo hablar con naturalidad de mis talentos y logros."
};
static const char *la_DIM_CAAS[4] = {
 "Preocupacion (mirar el futuro)", "Control (sentirse responsable)",
 "Curiosidad (explorar opciones)", "Confianza (creer en si mismo)"
};
static const int la_DIM_ITEM_CAAS[LA_N_CAAS] = {0,0,1,1,2,2,3,3};

static const char *la_ITEMS_CDDQ[LA_N_CDDQ] = {
 "1. No se que decisiones debo tomar para elegir bien mi camino.",
 "2. Necesito conocer mejor mis propios gustos y fortalezas.",
 "3. Me cuesta asumir la responsabilidad de decidir mi futuro.",
 "4. No he practicado como se toma una decision vocacional.",
 "5. Conozco poco las carreras, oficios o rutas de formación que existen.",
 "6. Me falta informacion sobre el mundo laboral y las oportunidades de mi region.",
 "7. Ignoro los pasos o requisitos para ingresar a la formacion que me interesa.",
 "8. Las personas importantes para mi me presionan hacia caminos distintos.",
 "9. Mis gustos y mis planes actuales se contradicen entre si.",
 "10. Evito pensar en el tema porque me abruma."
};
static const char *la_DIM_CDDQ[3] = {
 "Falta de preparacion para decidir",
 "Falta de informacion sobre carreras y trabajo",
 "Inconsistencia y conflictos externos"
};
static const int la_CLUSTER_CDDQ[LA_N_CDDQ]   = {0,0,0,0, 1,1,1, 2,2,2};
static const int la_N_CLUSTER_CDDQ[3]      = {4, 3, 3};

static const char *la_ENCABEZADO_CSV =
 "idSesion;idEstudiante;fecha;edad;grado;consentimiento;"
 "caas_pre;caas_ctl;caas_cur;caas_conf;caas_total;"
 "cddq_fp;cddq_fi;cddq_in;cddq_total;"
 "area_R;area_I;area_A;area_S;area_E;area_C;top1;top2;top3";

/* ------------------------------------------------------------------ */
/* 3. UTILIDADES ROBUSTAS DE ENTRADA Y TEXTO                           */
/* ------------------------------------------------------------------ */

/* Si el buffer terminó en medio de un carácter UTF-8, lo descarta. */
void la_recortarUtf8(char *s) {
    size_t len = strlen(s), i = len;
    while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) i--;
    if (i == 0) return;
    unsigned char lead = (unsigned char)s[i - 1];
    size_t need = (lead >= 0xF0) ? 4 : (lead >= 0xE0) ? 3 : (lead >= 0xC0) ? 2 : 1;
    if (len - (i - 1) < need) s[i - 1] = '\0';
}

/* Quita espacios al inicio y al final (en el mismo buffer). */
void la_recortarEspacios(char *s) {
    size_t ini = 0, fin = strlen(s);
    while (s[ini] && isspace((unsigned char)s[ini])) ini++;
    while (fin > ini && isspace((unsigned char)s[fin - 1])) fin--;
    memmove(s, s + ini, fin - ini);
    s[fin - ini] = '\0';
}

/* Lectura única y segura de una línea. Limpia el resto si la línea fue
   más larga que el buffer. Si la entrada termina (EOF) finaliza con aviso. */
void la_leerTexto(const char *mensaje, char *destino, size_t tam) {
    printf("%s", mensaje);
    fflush(stdout);
    if (fgets(destino, (int)tam, stdin) == NULL) {
        printf("\n[!] Entrada terminada de forma inesperada. Adios.\n");
        exit(EXIT_FAILURE);
    }
    size_t len = strlen(destino);
    if (len > 0 && destino[len - 1] != '\n' && len == tam - 1) {
        int c;
        while ((c = getchar()) != '\n' && c != EOF) { }
    }
    destino[strcspn(destino, "\r\n")] = '\0';
    la_recortarUtf8(destino);
}

/* Convierte el texto COMPLETO a entero. Devuelve 0 si no es válido. */
int la_convertirEntero(const char *texto, int *resultado) {
    char *fin;
    long valor;
    errno = 0;
    valor = strtol(texto, &fin, 10);
    while (*fin == ' ' || *fin == '\t' || *fin == '\n' || *fin == '\r') fin++;
    if (texto == fin || *fin != '\0' || errno == ERANGE ||
        valor < INT_MIN || valor > INT_MAX)
        return 0;
    *resultado = (int)valor;
    return 1;
}

/* Ayudas propias para no depender de <math.h> ni de -lm (como en el módulo 1). */
static int la_esFinito(double x) { return x == x && x <= DBL_MAX && x >= -DBL_MAX; }
static double la_absDouble(double x) { return x < 0.0 ? -x : x; }

/* Convierte el texto COMPLETO a double finito. Devuelve 0 si no es válido. */
int la_convertirDouble(const char *texto, double *resultado) {
    char *fin;
    double valor;
    errno = 0;
    valor = strtod(texto, &fin);
    while (*fin == ' ' || *fin == '\t' || *fin == '\n' || *fin == '\r') fin++;
    if (texto == fin || *fin != '\0' || errno == ERANGE || !la_esFinito(valor))
        return 0;
    *resultado = valor;
    return 1;
}

/* Lee un entero validado entre min y max. */
int la_leerEntero(const char *mensaje, int min, int max) {
    char linea[LA_MAXLIN];
    int valor;
    for (;;) {
        la_leerTexto(mensaje, linea, sizeof linea);
        if (la_convertirEntero(linea, &valor) && valor >= min && valor <= max)
            return valor;
        printf("   [!] Ingresa un numero entero entre %d y %d.\n", min, max);
    }
}

/* Escala Likert 1-5. */
int la_leerLikert(void) {
    return la_leerEntero("   Respuesta (1 = nada de acuerdo ... 5 = totalmente de acuerdo): ", 1, 5);
}

/* Pregunta sí/no. Devuelve 1 para sí, 0 para no. */
int la_leerSiNo(const char *mensaje) {
    char r[16];
    for (;;) {
        la_leerTexto(mensaje, r, sizeof r);
        if (!strcmp(r, "s") || !strcmp(r, "S") || !strcmp(r, "si") ||
            !strcmp(r, "SI") || !strcmp(r, "Si") || !strcmp(r, "sí")) return 1;
        if (!strcmp(r, "n") || !strcmp(r, "N") || !strcmp(r, "no") ||
            !strcmp(r, "NO") || !strcmp(r, "No")) return 0;
        printf("   [!] Responde s (sí) o n (no).\n");
    }
}

/* Minúsculas y sin tildes (UTF-8). Los demás símbolos multibyte se vuelven
   un espacio para no fusionar palabras vecinas. */
void la_normalizar(const char *origen, char *destino, size_t tam) {
    size_t i = 0, j = 0;
    unsigned char c;
    while ((c = (unsigned char)origen[i]) != '\0' && j + 2 < tam) {
        if (c < 0x80) {
            destino[j++] = (char)tolower(c);
            i++;
        } else if (c == 0xC3 && origen[i + 1] != '\0') {
            unsigned char c2 = (unsigned char)origen[i + 1];
            char mapeo;
            switch (c2) {
                case 0x81: case 0x80: case 0xA1: case 0xA0: mapeo = 'a'; break;
                case 0x89: case 0x88: case 0xA9: case 0xA8: mapeo = 'e'; break;
                case 0x8D: case 0xAD:                       mapeo = 'i'; break;
                case 0x93: case 0x92: case 0xB3: case 0xB2: mapeo = 'o'; break;
                case 0x9A: case 0x9C: case 0xBA: case 0xBC: mapeo = 'u'; break;
                case 0x91: case 0xB1:                       mapeo = 'n'; break;
                case 0x87: case 0xA7:                       mapeo = 'c'; break;
                default:                                    mapeo = ' '; break;
            }
            destino[j++] = mapeo;
            i += 2;
        } else {
            destino[j++] = ' ';
            i++;
            while (((unsigned char)origen[i] & 0xC0) == 0x80) i++;
        }
    }
    destino[j] = '\0';
}

/* Fecha y hora en texto. Devuelve 0 si el sistema no pudo darla. */
int la_cadenaTiempo(time_t t, char *buf, size_t tam) {
    struct tm *tm_info = localtime(&t);
    if (tm_info == NULL || strftime(buf, tam, "%Y-%m-%d %H:%M:%S", tm_info) == 0) {
        snprintf(buf, tam, "(fecha no disponible)");
        return 0;
    }
    return 1;
}

/* Detecta respuestas del tipo "no", "ninguna", "n/a". */
int la_respuestaNegativa(const char *texto) {
    char norm[64];
    static const char *NO[] = {"", "no", "ninguna", "ninguno", "nada", "na",
                               "n/a", "no aplica", NULL};
    la_normalizar(texto, norm, sizeof norm);
    la_recortarEspacios(norm);
    for (int i = 0; NO[i] != NULL; i++)
        if (strcmp(norm, NO[i]) == 0) return 1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* 4. ENTREVISTA NARRATIVA (núcleo Life Design)                        */
/* ------------------------------------------------------------------ */

void la_aplicarGenerales(LA_Sesion *s) {
    printf("\n1. DATOS GENERALES\n------------------\n");
    la_leerTexto("Nombre del estudiante: ", s->nombre, sizeof s->nombre);
    s->edad = la_leerEntero("Edad (10-100): ", 10, 100);
    la_leerTexto("Grado / grupo: ", s->grado, sizeof s->grado);
    la_leerTexto("Institucion educativa: ", s->institucion, sizeof s->institucion);
    la_leerTexto("Orientador(a): ", s->orientador, sizeof s->orientador);
    la_leerTexto("Modalidad (individual / grupal): ", s->modalidad, sizeof s->modalidad);
    la_leerTexto("Motivo de consulta: ", s->motivo, sizeof s->motivo);
}

void la_aplicarEquidad(LA_Sesion *s) {
    printf("\n2. CONTEXTO DE EQUIDAD (OPCIONAL)\n"
             "----------------------------------\n"
             "Estos datos NO influyen en tus resultados: se excluyen del motor de\n"
             "recomendacion y NO se guardan en el expediente. Solo sirven para\n"
             "adaptar las sugerencias de apoyo. Puedes dejar vacio con Enter.\n");
    la_leerTexto("Genero (opcional): ", s->genero, sizeof s->genero);
    la_leerTexto("Condicion de discapacidad o barrera de acceso (opcional): ",
              s->discapacidad, sizeof s->discapacidad);
    la_leerTexto("Zona (urbana / rural) (opcional): ", s->zona, sizeof s->zona);
}

void la_aplicarNarrativa(LA_Sesion *s) {
    printf("\n3. MODELOS A SEGUIR (ROLE MODELS)\n----------------------------------\n");
    la_leerTexto("1. Cuando eras peque o(a),  a quien admirabas mucho?: ", s->modelos, LA_MAX);
    la_leerTexto("2.  Queadmirabas de esas personas o personajes?: ", s->cualidades, LA_MAX);

    printf("\n4. REVISTAS, PROGRAMAS, CANALES O CUENTAS FAVORITAS\n"
             "---------------------------------------------------\n");
    la_leerTexto("1.  Que programas, canales, cuentas o videojuegos sigues?: ", s->contenidos, LA_MAX);
    la_leerTexto("2.  Cual es tu favorito y que te atrae de el?: ", s->favorito, LA_MAX);
    la_leerTexto("3. Si crearas tu propio canal o cuenta,  de que trataria?: ", s->canal, LA_MAX);

    printf("\n5. HISTORIA, LIBRO O PELICULA FAVORITA\n---------------------------------------\n");
    la_leerTexto("1.  Cual es tu historia, libro, pelicula o serie favorita?: ", s->historia, LA_MAX);
    la_leerTexto("2.  Que pasa en esa historia? Resume la trama: ", s->trama, LA_MAX);
    la_leerTexto("3.  Que parte de esa historia se parece a algo de tu vida?: ", s->relacion, LA_MAX);

    printf("\n6. DICHO O LEMA FAVORITO\n------------------------\n");
    la_leerTexto("1.  Tienes alguna frase, dicho, refran o lema favorito?: ", s->lema, LA_MAX);
    la_leerTexto("2.  Que significa esa frase para ti?: ", s->significado, LA_MAX);

    printf("\n7. RECUERDOS MAS TEMPRANOS (cuentalos con detalle)\n"
             "---------------------------------------------------\n");
    for (int r = 0; r < 3; r++) {
        printf("\nRECUERDO %d\n", r + 1);
        la_leerTexto(" Que pasa?: ", s->recuerdos[r], LA_MAX);
        la_leerTexto(" Que sentiste?: ", s->sentimientos[r], LA_MAX);
        la_leerTexto("Ponle un titulo corto: ", s->titulos[r], sizeof s->titulos[r]);
    }

    printf("\n8. MATERIAS ESCOLARES Y TIEMPO LIBRE\n------------------------------------\n");
    la_leerTexto("1.  Cuales son tus materias favoritas y por que?: ", s->materiasFav, LA_MAX);
    la_leerTexto("2.  Cuales son las que menos te gustan o son mas dificiles?: ", s->materiasDif, LA_MAX);
    la_leerTexto("3.  Que haces en tu tiempo libre?: ", s->tiempoLibre, LA_MAX);
    la_leerTexto("4.  En que actividad dicen los demas que eres bueno(a)?: ", s->habilidades, LA_MAX);

    printf("\n9. CIERRE: COCONSTRUCCION DEL PROYECTO DE VIDA\n"
             "----------------------------------------------\n");
    la_leerTexto("1. Completa: Yo soy alguien que... ", s->autorretrato, LA_MAX);
    la_leerTexto("2.  Que problema, reto o pregunta quieres resolver en tu vida?: ", s->problema, LA_MAX);
    la_leerTexto("3.  Que 2 o 3 campos, carreras u oficios te gustaria explorar?: ", s->campos, LA_MAX);
    la_leerTexto("4.  Que accion concreta puedes realizar en las proximas dos semanas?: ",
              s->proximoPaso, LA_MAX);
}

/* ------------------------------------------------------------------ */
/* 5. MINI-ESCALAS EXPLORATORIAS (sin validación psicométrica)         */
/* ------------------------------------------------------------------ */

/* Puntos de corte PROVISIONALES: no existe baremo validado. */
const char *la_interpretarNivel(double media) {
    if (media >= 3.5) return "alto (referencial)";
    if (media >= 2.5) return "medio (referencial)";
    return "bajo (referencial)";
}

void la_aplicarMiniCAAS(LA_Sesion *s) {
    int suma[4] = {0,0,0,0};
    printf("\n10. TU ADAPTABILIDAD DE CARRERA (escala exploratoria inspirada en la CAAS)\n"
             "---------------------------------------------------------------------------\n");
    for (int i = 0; i < LA_N_CAAS; i++) {
        printf("%s\n", la_ITEMS_CAAS[i]);
        suma[la_DIM_ITEM_CAAS[i]] += la_leerLikert();
    }
    for (int d = 0; d < 4; d++) s->caas[d] = suma[d] / 2.0;
    s->caasTotal = (suma[0] + suma[1] + suma[2] + suma[3]) / (double)LA_N_CAAS;
}

void la_aplicarMiniCDDQ(LA_Sesion *s) {
    int suma[3] = {0,0,0};
    printf("\n11. TUS DIFICULTADES PARA DECIDIR (escala exploratoria inspirada en la CDDQ)\n"
             "-----------------------------------------------------------------------------\n");
    for (int i = 0; i < LA_N_CDDQ; i++) {
        printf("%s\n", la_ITEMS_CDDQ[i]);
        suma[la_CLUSTER_CDDQ[i]] += la_leerLikert();
    }
    for (int c = 0; c < 3; c++) s->cddq[c] = suma[c] / (double)la_N_CLUSTER_CDDQ[c];
    s->cddqTotal = (suma[0] + suma[1] + suma[2]) / (double)LA_N_CDDQ;
}

/* ------------------------------------------------------------------ */
/* 6. MOTOR DE RECOMENDACIÓN (léxico mejorado, Nivel 1)                */
/* ------------------------------------------------------------------ */

/* Divide un texto en palabras normalizadas; marca los inicios de cláusula. */
void la_tokenizar(const char *texto, LA_Tokens *tk) {
    char norm[LA_MAX + 8];
    size_t i = 0;
    int corte = 1;
    la_normalizar(texto, norm, sizeof norm);
    tk->n = 0;
    while (norm[i] != '\0') {
        if (isalnum((unsigned char)norm[i])) {
            size_t l = 0;
            int guardar = (tk->n < LA_MAXTOK);
            while (isalnum((unsigned char)norm[i])) {
                if (guardar && l < LA_LONTOK - 1) tk->t[tk->n][l++] = norm[i];
                i++;
            }
            if (guardar) {
                tk->t[tk->n][l] = '\0';
                tk->corte[tk->n] = (unsigned char)corte;
                tk->n++;
            }
            corte = 0;
        } else {
            if (strchr(".,;:!?()", norm[i]) != NULL) corte = 1;
            i++;
        }
    }
}

static int la_estaEn(const char *palabra, const char *lista[]) {
    for (int i = 0; lista[i] != NULL; i++)
        if (strcmp(palabra, lista[i]) == 0) return 1;
    return 0;
}

static int la_esNegador(const char *p) {
    static const char *L[] = {"no","nunca","jamas","ni","tampoco","odio","detesto",
                              "evito","aburre","aburren","aburro","rechazo",
                              "malo","mala", NULL};
    return la_estaEn(p, L);
}

static int la_esRuptura(const char *p) {
    static const char *L[] = {"pero","sino","aunque","mientras", NULL};
    return la_estaEn(p, L);
}

/* ¿La palabra idx está negada? Se miran hasta 4 palabras atrás sin cruzar
   puntuación ni conectores adversativos ("pero", "sino"...). */
int la_estaNegado(const LA_Tokens *tk, int idx) {
    int k = idx;
    for (int paso = 0; paso < 4; paso++) {
        if (tk->corte[k]) return 0;
        k--;
        if (k < 0) return 0;
        if (la_esRuptura(tk->t[k])) return 0;
        if (la_esNegador(tk->t[k])) return 1;
    }
    return 0;
}

/* Coincidencia por inicio de palabra; con '$' al final, palabra completa. */
int la_claveCoincide(const char *tok, const char *clave) {
    size_t lc = strlen(clave);
    if (lc > 0 && clave[lc - 1] == '$') {
        lc--;
        if (strncmp(tok, clave, lc) != 0) return 0;
        const char *resto = tok + lc;
        return resto[0] == '\0' || (resto[0] == 's' && resto[1] == '\0');
    }
    return strncmp(tok, clave, lc) == 0;
}

enum { LA_EV_NO = 0, LA_EV_SI = 1, LA_EV_NEGADA = 2 };

/* Estado de una clave en un texto: no aparece, aparece, o solo negada. */
int la_evaluarClave(const LA_Tokens *tk, const char *clave) {
    int vistaNegada = 0;
    for (int i = 0; i < tk->n; i++) {
        if (!la_claveCoincide(tk->t[i], clave)) continue;
        if (la_estaNegado(tk, i)) vistaNegada = 1;
        else return LA_EV_SI;
    }
    return vistaNegada ? LA_EV_NEGADA : LA_EV_NO;
}

/* Cuenta claves del área presentes (cada clave una vez) y claves negadas. */
int la_contarCoincidencias(const LA_Tokens *tk, const char *const claves[], int *negadas) {
    int total = 0;
    if (negadas) *negadas = 0;
    for (int k = 0; claves[k] != NULL; k++) {
        int e = la_evaluarClave(tk, claves[k]);
        if (e == LA_EV_SI) total++;
        else if (e == LA_EV_NEGADA && negadas) (*negadas)++;
    }
    return total;
}

void la_agregarCanal(LA_Motor *m, const char *titulo, const char *texto, double peso) {
    if (m->n >= LA_N_CANALES || texto == NULL || texto[0] == '\0') return;
    LA_Canal *c = &m->canales[m->n++];
    snprintf(c->titulo, sizeof c->titulo, "%s", titulo);
    c->texto = texto;
    c->peso = peso;
    la_tokenizar(texto, &c->tok);
}

/* Fuentes combinadas (enfoque híbrido). Los pesos son decisiones de diseño
   NO validadas empíricamente:
     narrativa de vida (0.5-1.0) | fortalezas (1.2-1.6) | proyecto (1.4)      */
void la_construirCanales(const LA_Sesion *s, LA_Motor *m) {
    char titulo[48];
    m->n = 0;
    la_agregarCanal(m, "Modelos a seguir (cualidades)", s->cualidades, 1.0);
    la_agregarCanal(m, "Contenidos favoritos",          s->contenidos, 1.0);
    la_agregarCanal(m, "Historia favorita",             s->historia,   0.8);
    la_agregarCanal(m, "Trama de la historia",          s->trama,      0.8);
    la_agregarCanal(m, "Lema y su significado",         s->significado,0.6);
    la_agregarCanal(m, "Autorretrato",                  s->autorretrato, 0.8);
    for (int r = 0; r < 3; r++) {
        snprintf(titulo, sizeof titulo, "Titulo del recuerdo %d", r + 1);
        la_agregarCanal(m, titulo, s->titulos[r], 0.5);
    }
    la_agregarCanal(m, "Materias favoritas",            s->materiasFav, 1.6);
    la_agregarCanal(m, "Habilidades reconocidas",       s->habilidades, 1.6);
    la_agregarCanal(m, "Tiempo libre",                  s->tiempoLibre, 1.2);
    la_agregarCanal(m, "Campos que desea explorar",     s->campos,      1.4);
    la_agregarCanal(m, "Su propio canal o cuenta",      s->canal,       1.4);
}

/* Cada canal reparte su peso entre las áreas en proporción a sus
   coincidencias y se satura: textos largos no pesan más que los cortos. */
void la_calcularPuntajes(const LA_Motor *m, double puntajes[], int *evidencia, int *negadas) {
    *evidencia = 0;
    *negadas = 0;
    for (int a = 0; a < LA_N_AREAS; a++) puntajes[a] = 0.0;
    for (int c = 0; c < m->n; c++) {
        int hits[LA_N_AREAS], total = 0;
        for (int a = 0; a < LA_N_AREAS; a++) {
            int neg = 0;
            hits[a] = la_contarCoincidencias(&m->canales[c].tok, la_AREAS[a].claves, &neg);
            total += hits[a];
            *negadas += neg;
        }
        if (total == 0) continue;
        double fuerza = (total >= LA_SATURACION ? LA_SATURACION : total) / (double)LA_SATURACION;
        for (int a = 0; a < LA_N_AREAS; a++)
            puntajes[a] += m->canales[c].peso * fuerza * hits[a] / total;
        *evidencia += total;
    }
}

/* Ranking descendente; el orden es estable en caso de empate. */
void la_ordenarRanking(const double puntajes[], int ranking[]) {
    for (int a = 0; a < LA_N_AREAS; a++) ranking[a] = a;
    for (int i = 1; i < LA_N_AREAS; i++) {
        int actual = ranking[i], j = i - 1;
        while (j >= 0 && puntajes[ranking[j]] < puntajes[actual]) {
            ranking[j + 1] = ranking[j];
            j--;
        }
        ranking[j + 1] = actual;
    }
}

/* Orquesta el motor: canales -> puntajes -> ranking. */
void la_analizarSesion(LA_Sesion *s, LA_Motor *m) {
    la_construirCanales(s, m);
    la_calcularPuntajes(m, s->areas, &s->evidenciaTotal, &s->negadasTotal);
    la_ordenarRanking(s->areas, s->ranking);
}

/* Explicabilidad: qué palabras de qué respuestas activaron (o se ignoraron
   por negación) en el área indicada. */
void la_explicarArea(const LA_Motor *m, int area) {
    int mostradas = 0;
    printf("\n    Por que se sugiere \"%s\"?\n", la_AREAS[area].nombre);
    for (int c = 0; c < m->n && mostradas < 8; c++) {
        for (int k = 0; la_AREAS[area].claves[k] != NULL && mostradas < 8; k++) {
            int e = la_evaluarClave(&m->canales[c].tok, la_AREAS[area].claves[k]);
            if (e == LA_EV_NO) continue;
            printf("   %s \"%s\" en [%s] (peso %.1f)%s\n",
                   e == LA_EV_SI ? "+" : "-", la_AREAS[area].claves[k],
                   m->canales[c].titulo, m->canales[c].peso,
                   e == LA_EV_NEGADA ? "  <- negada: no suma" : "");
            mostradas++;
        }
    }
    if (mostradas == 0)
        printf("   (sin coincidencias directas en tus respuestas)\n");
}

/* ------------------------------------------------------------------ */
/* 7. INFORMES                                                         */
/* ------------------------------------------------------------------ */

static const char *la_nombreArea(int idx) {
    return (idx >= 0 && idx < LA_N_AREAS) ? la_AREAS[idx].nombre : "(sin evidencia)";
}

/* Barra ASCII proporcional al puntaje (20 columnas). */
void la_barra(double puntaje, double maximo) {
    int n = (maximo > 0) ? (int)((puntaje / maximo) * 20.0 + 0.5) : 0;
    if (n < 0) n = 0;
    if (n > 20) n = 20;
    putchar('|');
    for (int i = 0; i < n; i++) putchar('#');
    for (int i = n; i < 20; i++) putchar('.');
    putchar('|');
}

void la_imprimirDatosEstudiante(const LA_Sesion *s) {
    printf("\n==================================================\n"
             "       INFORME VOCACIONAL PERSONALIZADO\n"
             "==================================================\n"
             "Estudiante: %s (%d a os)   |   Grado: %s\n"
             "Fecha: %s   |   Orientador(a): %s\n",
             s->nombre, s->edad, s->grado, s->fechaSistema, s->orientador);
}

void la_imprimirResultadosCAAS(const LA_Sesion *s) {
    printf("\nADAPTABILIDAD DE CARRERA (escala exploratoria, 1 a 5)\n");
    for (int d = 0; d < 4; d++)
        printf(" - %-34s %.1f  [%s]\n", la_DIM_CAAS[d], s->caas[d], la_interpretarNivel(s->caas[d]));
    printf(" - %-34s %.1f  [%s]\n", "PUNTAJE TOTAL",
           s->caasTotal, la_interpretarNivel(s->caasTotal));
}

void la_imprimirResultadosCDDQ(const LA_Sesion *s) {
    printf("\nDIFICULTADES PARA DECIDIR (escala exploratoria, 1 a 5; mayor = mas barrera)\n");
    for (int c = 0; c < 3; c++)
        printf(" - %-46s %.1f\n", la_DIM_CDDQ[c], s->cddq[c]);
    printf(" - %-46s %.1f\n", "PUNTAJE TOTAL", s->cddqTotal);
    printf(" Nota: son indicadores exploratorios, sin validacion ni baremos oficiales.\n");
}

void la_imprimirRankingVocacional(const LA_Sesion *s, const LA_Motor *m) {
    double maximo = s->areas[s->ranking[0]], suma = 0.0;
    for (int a = 0; a < LA_N_AREAS; a++) suma += s->areas[a];

    printf("\nAREAS VOCACIONALES SUGERIDAS (motor lexico con reglas de negacion)\n");
    if (maximo <= 0.0) {
        printf(" Tus respuestas no dieron pistas suficientes para ordenar las areas.\n");
        return;
    }
    for (int i = 0; i < LA_N_AREAS; i++) {
        int a = s->ranking[i];
        if (s->areas[a] <= 0.0) break;
        printf(" %d. %-24s %5.1f pts (%2.0f%%) ", i + 1, la_AREAS[a].nombre,
               s->areas[a], 100.0 * s->areas[a] / suma);
        la_barra(s->areas[a], maximo);
        printf("\n     %s\n", la_AREAS[a].desc);
    }
    if (s->areas[s->ranking[1]] > 0.0 &&
        s->areas[s->ranking[0]] - s->areas[s->ranking[1]] < 0.1 * maximo)
        printf(" Las dos primeras areas estan muy cercanas: no leas el orden como\n"
               " una jerarquia regida; conviene explorar ambas.\n");

    for (int i = 0; i < 3 && s->areas[s->ranking[i]] > 0.0; i++)
        la_explicarArea(m, s->ranking[i]);
    if (s->negadasTotal > 0)
        printf("\n Se ignoraron %d coincidencia(s) por estar negadas en tus respuestas.\n",
               s->negadasTotal);
}

void la_generarPlanAccion(const LA_Sesion *s) {
    char fechaCita[24];
    la_cadenaTiempo(time(NULL) + 14 * 24 * 3600, fechaCita, sizeof fechaCita);
    printf("\nPLAN DE ACCION PARA LAS PROXIMAS 2 SEMANAS (revision sugerida: %s)\n"
             " - Objetivo: explorar el area \"%s\".\n"
             " - Accion comprometida: %s\n"
             " - Reto personal a resolver: %s\n",
             fechaCita,
             s->areas[s->ranking[0]] > 0.0 ? la_AREAS[s->ranking[0]].nombre
                                           : "(definir con el orientador)",
             s->proximoPaso[0] ? s->proximoPaso : "(definir con el orientador)",
             s->problema[0]    ? s->problema    : "(definir con el orientador)");

    if (s->cddq[1] >= 3.0)
        printf(" - Por falta de informacion: busca que es y como se trabaja en esa area\n"
               "   (videos, charlas, visitas o entrevistas a profesionales).\n");
    if (s->cddq[0] >= 3.0)
        printf(" - Por falta de preparacion: practica una decision peque a esta semana\n"
               "   (elige una actividad extracurricular y evaluala el viernes).\n");
    if (s->cddq[2] >= 3.0)
        printf(" - Por inconsistencia o presion externa: conversa en familia tus razones\n"
               "   con ayuda del orientador(a) antes de decidir.\n");
    if (!la_respuestaNegativa(s->discapacidad) || strstr(s->zona, "rural") != NULL)
        printf(" - Ajuste de accesibilidad: pide al orientador(a) recursos y apoyos\n"
               "   disponibles para tu contexto (becas, ayudas, conectividad).\n");
}

void la_imprimirAdvertencias(const LA_Sesion *s) {
    if (s->evidenciaTotal < 6)
        printf("\n[!] AVISO DE EXPLORACION (arranque en frio): tus respuestas dan pocas\n"
                 "    pistas vocacionales. Habla con tu orientador(a) y vuelve a aplicar\n"
                 "    la encuesta despues de explorar actividades de las seis areas.\n");
    printf("\nEQUIDAD Y SUPERVISION HUMANA\n"
             " - Genero (%s), discapacidad (%s) y zona (%s) se excluyeron del motor.\n"
             " - Este informe es un APOYO para conversar con tu orientador(a): no es un\n"
             "   diagnostico ni reemplaza su criterio profesional. El motor solo busca\n"
             "   palabras clave: no entiende ironia, sininimos ni contexto completo.\n",
             s->genero[0] ? "registrado, no usado" : "no registrado",
             s->discapacidad[0] ? "registrada, no usada" : "no registrada",
             s->zona[0] ? "registrada, no usada" : "no registrada");
}

void la_informeVocacional(const LA_Sesion *s, const LA_Motor *m) {
    la_imprimirDatosEstudiante(s);
    la_imprimirResultadosCAAS(s);
    la_imprimirResultadosCDDQ(s);
    la_imprimirRankingVocacional(s, m);
    la_generarPlanAccion(s);
    la_imprimirAdvertencias(s);
}

void la_resumenNarrativo(const LA_Sesion *s) {
    printf("\n==================================================\n"
             "            RESUMEN DE LA ENTREVISTA\n"
             "==================================================\n"
             "Nombre: %s | Edad: %d | Grado: %s | Institución: %s\n"
             "Modalidad: %s | Motivo: %s\n"
             "\nMODELOS: %s (admirabas: %s)\n"
             "CONTENIDOS: %s | Tu canal traria de: %s\n"
             "HISTORIA: %s | Se parece a tu vida en: %s\n"
             "LEMA: %s | Significa: %s\n",
             s->nombre, s->edad, s->grado, s->institucion,
             s->modalidad, s->motivo,
             s->modelos, s->cualidades, s->contenidos, s->canal,
             s->historia, s->relacion, s->lema, s->significado);
    for (int r = 0; r < 3; r++)
        printf("RECUERDO %d [%s]: %s (sentiste: %s)\n",
               r + 1, s->titulos[r], s->recuerdos[r], s->sentimientos[r]);
    printf("MATERIAS FAVORITAS: %s | DifiCILES: %s\n"
             "TIEMPO LIBRE: %s | HABILIDADES: %s\n"
             "YO SOY ALGUIEN QUE: %s\n"
             "PROXIMO PASO: %s\n",
             s->materiasFav, s->materiasDif, s->tiempoLibre, s->habilidades,
             s->autorretrato, s->proximoPaso);
}

/* ------------------------------------------------------------------ */
/* 8. PERSISTENCIA Y SEGUIMIENTO LONGITUDINAL                          */
/* ------------------------------------------------------------------ */

/* Identificador válido: 4-31 caracteres [A-Z0-9-_] (evita rutas peligrosas). */
int la_idValido(const char *id) {
    size_t n = strlen(id);
    if (n < 4 || n > 31) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)id[i];
        if (!(isalnum(c) || c == '-' || c == '_')) return 0;
    }
    return 1;
}

void la_rutaHistorial(const char *id, char *ruta, size_t tam) {
    snprintf(ruta, tam, "historial_%s.csv", id);
}

int la_existeArchivo(const char *ruta) {
    FILE *f = fopen(ruta, "r");
    if (f == NULL) return 0;
    fclose(f);
    return 1;
}

/* Identificador permanente nuevo y sin colisiones con archivos existentes. */
int la_generarIdEstudiante(char *id, size_t tam) {
    for (int intento = 0; intento < 100; intento++) {
        char dia[16] = "00000000", ruta[96];
        time_t t = time(NULL);
        struct tm *tm_info = localtime(&t);
        if (tm_info) strftime(dia, sizeof dia, "%Y%m%d", tm_info);
        unsigned aleatorio = (((unsigned)rand() & 0xFFFu) << 12) | ((unsigned)rand() & 0xFFFu);
        snprintf(id, tam, "EST-%s-%06X", dia, aleatorio);
        la_rutaHistorial(id, ruta, sizeof ruta);
        if (!la_existeArchivo(ruta)) return 1;
    }
    return 0;
}

/* Escribe un campo CSV; entre comillas si contiene ; " o salto de línea. */
static int la_escribirCampo(FILE *f, const char *s) {
    if (strpbrk(s, ";\"\r\n") == NULL) return fputs(s, f) >= 0;
    if (fputc('"', f) == EOF) return 0;
    for (; *s; s++) {
        if (*s == '"' && fputc('"', f) == EOF) return 0;
        if (fputc(*s, f) == EOF) return 0;
    }
    return fputc('"', f) != EOF;
}

static int la_separador(FILE *f) { return fputc(';', f) != EOF; }

/* AGREGA una sesión al historial del estudiante (nunca sobrescribe). */
int la_guardarRegistro(const LA_Registro *r) {
    char ruta[96];
    la_rutaHistorial(r->idEstudiante, ruta, sizeof ruta);
    int existia = la_existeArchivo(ruta);
    FILE *f = fopen(ruta, "a");
    if (f == NULL) {
        printf("[!] No se pudo abrir el archivo %s\n", ruta);
        return 0;
    }
#ifdef ORIENTAVIDA_POSIX
    if (!existia) chmod(ruta, S_IRUSR | S_IWUSR);
#endif
    int ok = 1;
    if (!existia)
        ok = fprintf(f, "#ORIENTAVIDA;formato=%s\n%s\n", LA_VERSION, la_ENCABEZADO_CSV) >= 0;
    ok = ok && la_escribirCampo(f, r->idSesion)     && la_separador(f)
            && la_escribirCampo(f, r->idEstudiante) && la_separador(f)
            && la_escribirCampo(f, r->fecha)        && la_separador(f)
            && fprintf(f, "%d;", r->edad) >= 0
            && la_escribirCampo(f, r->grado)        && la_separador(f)
            && fprintf(f, "%d;", r->consentimiento) >= 0
            && fprintf(f, "%.3f;%.3f;%.3f;%.3f;%.3f;",
                       r->caas[0], r->caas[1], r->caas[2], r->caas[3], r->caasTotal) >= 0
            && fprintf(f, "%.3f;%.3f;%.3f;%.3f;",
                       r->cddq[0], r->cddq[1], r->cddq[2], r->cddqTotal) >= 0;
    for (int a = 0; a < LA_N_AREAS; a++)
        ok = ok && fprintf(f, "%.4f;", r->areas[a]) >= 0;
    ok = ok && fprintf(f, "%d;%d;%d\n", r->top[0], r->top[1], r->top[2]) >= 0;
    if (fflush(f) != 0 || ferror(f)) ok = 0;
    if (fclose(f) != 0) ok = 0;
    if (!ok) printf("[!] Error al escribir en %s: el expediente puede estar incompleto.\n", ruta);
    return ok;
}

/* Separa una línea CSV (separador ';', comillas dobles) EN SITIO.
   Devuelve el número de campos, o -1 si la línea está malformada. */
int la_separarCampos(char *p, char *campos[], int max) {
    int n = 0;
    for (;;) {
        if (n >= max) return -1;
        char *dst = p;
        campos[n++] = dst;
        if (*p == '"') {
            p++;
            for (;;) {
                if (*p == '\0') return -1;
                if (*p == '"') {
                    if (p[1] == '"') { *dst++ = '"'; p += 2; }
                    else { p++; break; }
                } else {
                    *dst++ = *p++;
                }
            }
            if (*p != ';' && *p != '\0') return -1;
        } else {
            while (*p != ';' && *p != '\0') *dst++ = *p++;
        }
        int fin = (*p == '\0');
        *dst = '\0';
        if (fin) return n;
        p++;
    }
}

/* Valida rangos y coherencia interna de un registro. */
int la_registroValido(const LA_Registro *r, const char *idEsperado) {
    if (strcmp(r->idEstudiante, idEsperado) != 0) return 0;
    if (r->edad < 10 || r->edad > 100) return 0;
    for (int d = 0; d < 4; d++) if (r->caas[d] < 1.0 || r->caas[d] > 5.0) return 0;
    for (int c = 0; c < 3; c++) if (r->cddq[c] < 1.0 || r->cddq[c] > 5.0) return 0;
    if (r->caasTotal < 1.0 || r->caasTotal > 5.0) return 0;
    if (r->cddqTotal < 1.0 || r->cddqTotal > 5.0) return 0;
    for (int a = 0; a < LA_N_AREAS; a++) if (r->areas[a] < 0.0) return 0;
    double mediaCaas = (r->caas[0] + r->caas[1] + r->caas[2] + r->caas[3]) / 4.0;
    double mediaCddq = (r->cddq[0] * 4 + r->cddq[1] * 3 + r->cddq[2] * 3) / 10.0;
    if (la_absDouble(mediaCaas - r->caasTotal) > 0.02) return 0;
    if (la_absDouble(mediaCddq - r->cddqTotal) > 0.02) return 0;
    for (int i = 0; i < 3; i++) {
        if (r->top[i] < -1 || r->top[i] >= LA_N_AREAS) return 0;
        for (int j = 0; j < i; j++)
            if (r->top[i] >= 0 && r->top[i] == r->top[j]) return 0;
    }
    return 1;
}

/* Convierte los campos de texto a un Registro. 0 si algún número es inválido. */
int la_registroDesdeCampos(char *c[], LA_Registro *r) {
    memset(r, 0, sizeof *r);
    snprintf(r->idSesion, sizeof r->idSesion, "%s", c[0]);
    snprintf(r->idEstudiante, sizeof r->idEstudiante, "%s", c[1]);
    snprintf(r->fecha, sizeof r->fecha, "%s", c[2]);
    snprintf(r->grado, sizeof r->grado, "%s", c[4]);
    if (!la_convertirEntero(c[3], &r->edad)) return 0;
    if (!la_convertirEntero(c[5], &r->consentimiento)) return 0;
    for (int d = 0; d < 4; d++) if (!la_convertirDouble(c[6 + d], &r->caas[d])) return 0;
    if (!la_convertirDouble(c[10], &r->caasTotal)) return 0;
    for (int k = 0; k < 3; k++) if (!la_convertirDouble(c[11 + k], &r->cddq[k])) return 0;
    if (!la_convertirDouble(c[14], &r->cddqTotal)) return 0;
    for (int a = 0; a < LA_N_AREAS; a++) if (!la_convertirDouble(c[15 + a], &r->areas[a])) return 0;
    for (int i = 0; i < 3; i++) if (!la_convertirEntero(c[21 + i], &r->top[i])) return 0;
    return 1;
}

/* Carga las sesiones VÁLIDAS del estudiante. Devuelve cuántas cargó, o -1
   si no existe el expediente. *omitidos cuenta filas dañadas o inválidas. */
int la_cargarHistorial(const char *id, LA_Registro regs[], int max, int *omitidos) {
    char ruta[96], linea[LA_MAXLIN];
    la_rutaHistorial(id, ruta, sizeof ruta);
    FILE *f = fopen(ruta, "r");
    if (f == NULL) return -1;
    int n = 0;
    *omitidos = 0;
    while (fgets(linea, sizeof linea, f) != NULL) {
        size_t len = strlen(linea);
        if (len > 0 && linea[len - 1] != '\n' && !feof(f)) {   /* línea demasiado larga */
            int c;
            while ((c = fgetc(f)) != '\n' && c != EOF) { }
            (*omitidos)++;
            continue;
        }
        linea[strcspn(linea, "\r\n")] = '\0';
        if (linea[0] == '\0' || linea[0] == '#' || strncmp(linea, "idSesion;", 9) == 0)
            continue;
        char *campos[LA_N_CAMPOS + 1];
        LA_Registro r;
        if (la_separarCampos(linea, campos, LA_N_CAMPOS + 1) != LA_N_CAMPOS ||
            !la_registroDesdeCampos(campos, &r) || !la_registroValido(&r, id) || n >= max) {
            (*omitidos)++;
            continue;
        }
        regs[n++] = r;
    }
    fclose(f);
    return n;
}

void la_registroDesdeSesion(const LA_Sesion *s, const char *idEst, int numSesion,
                         int consentimiento, LA_Registro *r) {
    memset(r, 0, sizeof *r);
    snprintf(r->idEstudiante, sizeof r->idEstudiante, "%s", idEst);
    snprintf(r->idSesion, sizeof r->idSesion, "%s-S%03d", idEst, numSesion);
    snprintf(r->fecha, sizeof r->fecha, "%s", s->fechaSistema);
    snprintf(r->grado, sizeof r->grado, "%s", s->grado);
    r->edad = s->edad;
    r->consentimiento = consentimiento;
    memcpy(r->caas, s->caas, sizeof r->caas);
    r->caasTotal = s->caasTotal;
    memcpy(r->cddq, s->cddq, sizeof r->cddq);
    r->cddqTotal = s->cddqTotal;
    memcpy(r->areas, s->areas, sizeof r->areas);
    for (int i = 0; i < 3; i++)
        r->top[i] = (s->areas[s->ranking[i]] > 0.0) ? s->ranking[i] : -1;
}

void la_imprimirComparacion(const char *etiqueta, double v1, double v2, int mejorConMas) {
    double delta = v2 - v1;
    const char *flecha = (delta > 0.05) ? "SUBIO" : (delta < -0.05 ? "BAJO" : "ESTABLE");
    const char *evaluacion = "";
    if (delta > 0.05)       evaluacion = mejorConMas ? "MEJORA" : "ATENCION";
    else if (delta < -0.05) evaluacion = mejorConMas ? "ATENCION" : "MEJORA";
    printf(" %-30s %.2f -> %.2f  (%+0.2f) %s %s\n", etiqueta, v1, v2, delta, flecha, evaluacion);
}

void la_informeProgreso(const LA_Registro *a, const LA_Registro *b) {
    printf("\n==================================================\n"
             "        INFORME DE PROGRESO (SEGUIMIENTO)\n"
             "==================================================\n"
             "Estudiante     : %s\n"
             "Sesión inicial : %s  [%s]\n"
             "Sesión actual  : %s  [%s]\n\n",
             a->idEstudiante, a->idSesion, a->fecha, b->idSesion, b->fecha);

    printf("ADAPTABILIDAD DE CARRERA (subir es positivo):\n");
    for (int d = 0; d < 4; d++) la_imprimirComparacion(la_DIM_CAAS[d], a->caas[d], b->caas[d], 1);
    la_imprimirComparacion("TOTAL", a->caasTotal, b->caasTotal, 1);

    printf("DIFICULTADES PARA DECIDIR (bajar es positivo):\n");
    for (int c = 0; c < 3; c++) la_imprimirComparacion(la_DIM_CDDQ[c], a->cddq[c], b->cddq[c], 0);
    la_imprimirComparacion("TOTAL", a->cddqTotal, b->cddqTotal, 0);

    printf("\nAREAS PRINCIPALES:\n"
             " - Al inicio  : 1) %s  2) %s  3) %s\n"
             " - Actualmente: 1) %s  2) %s  3) %s\n",
             la_nombreArea(a->top[0]), la_nombreArea(a->top[1]), la_nombreArea(a->top[2]),
             la_nombreArea(b->top[0]), la_nombreArea(b->top[1]), la_nombreArea(b->top[2]));

    double progreso = (b->caasTotal - a->caasTotal) - (b->cddqTotal - a->cddqTotal);
    printf("\nCONCLUSION AUTOMATICA (exploratoria): ");
    if (progreso > LA_UMBRAL_CAMBIO)
        printf("progreso favorable: la adaptabilidad subia y/o las barreras bajaron.\n"
               "Sugerencia: mantener el plan de exploracion y ampliarlo.\n");
    else if (progreso < -LA_UMBRAL_CAMBIO)
        printf("señales de estancamiento: conviene una sesión individual con el\n"
               "orientador(a) para revisar el plan de acción.\n");
    else
        printf("evolucion estable: continuar el plan de accion y volver a medir\n"
               "en la siguiente aplicacion.\n");
    printf("Los cambios peque os pueden deberse al error de medicion. La decision\n"
           "final siempre se coconstruye con el orientador(a).\n");
}

/* ------------------------------------------------------------------ */
/* 9. FLUJOS DE LA APLICACIÓN                                          */
/* ------------------------------------------------------------------ */

/* Pide el código del estudiante: vacío = crear uno nuevo. */
int la_pedirIdEstudiante(char *id, size_t tam) {
    char entrada[64], ruta[96];
    for (;;) {
        la_leerTexto("Tu codigo de estudiante (Enter si es tu primera vez): ", entrada, sizeof entrada);
        la_recortarEspacios(entrada);
        if (entrada[0] == '\0') {
            if (!la_generarIdEstudiante(id, tam)) {
                printf("[!] No se pudo generar un codigo unico.\n");
                return 0;
            }
            printf("\n>>> Tu nuevo codigo es: %s\n>>> Anotalo: lo necesitarias para tu seguimiento.\n", id);
            return 1;
        }
        for (char *p = entrada; *p; p++) *p = (char)toupper((unsigned char)*p);
        la_rutaHistorial(entrada, ruta, sizeof ruta);
        if (la_idValido(entrada) && la_existeArchivo(ruta)) {
            snprintf(id, tam, "%s", entrada);
            return 1;
        }
        printf("   [!] No encuentro ese codigo. Revisalo o presiona Enter para crear uno nuevo.\n");
    }
}

void la_guardarSiAutoriza(const LA_Sesion *s) {
    printf("\nGUARDADO DE RESULTADOS\n"
             "Solo se guardan resultados NUMERICOS (escalas, puntajes por area, edad,\n"
             "grado y fecha) bajo un codigo. NO se guarda tu nombre ni tus respuestas.\n");
    if (!la_leerSiNo("¿Autorizas guardar estos resultados para tu seguimiento? (s/n): ")) {
        printf("Entendido: no se guarda nada.\n");
        return;
    }
    if (s->edad < 18 &&
        !la_leerSiNo("Eres menor de edad:  tu acudiente autoriza el guardado? (s/n): ")) {
        printf("Sin autorizacion del acudiente no se guarda nada.\n");
        return;
    }
    char id[32];
    if (!la_pedirIdEstudiante(id, sizeof id)) return;

    LA_Registro *previos = malloc(LA_MAX_REGISTROS * sizeof *previos);
    if (previos == NULL) { printf("[!] Memoria insuficiente.\n"); return; }
    int omitidos = 0;
    int n = la_cargarHistorial(id, previos, LA_MAX_REGISTROS, &omitidos);
    free(previos);
    if (n < 0) { n = 0; omitidos = 0; }

    LA_Registro r;
    la_registroDesdeSesion(s, id, n + omitidos + 1, 1, &r);
    if (la_guardarRegistro(&r))
        printf("\n[OK] Sesion %s agregada a historial_%s.csv\n", r.idSesion, id);
}

int la_nuevaEntrevista(void) {
    LA_Sesion *s = calloc(1, sizeof *s);
    LA_Motor  *m = malloc(sizeof *m);
    if (s == NULL || m == NULL) {
        printf("[!] Memoria insuficiente.\n");
        free(s); free(m);
        return 1;
    }
    la_cadenaTiempo(time(NULL), s->fechaSistema, sizeof s->fechaSistema);
    snprintf(s->fecha, sizeof s->fecha, "%.10s", s->fechaSistema);

    printf("==================================================\n"
           "  ORIENTAVIDA %s - DISE O DE VIDA (LIFE DESIGN)\n"
           "  Encuesta de Construccion de Carrera + analisis\n"
           "==================================================\n"
           "Privacidad: tus respuestas se usan solo durante esta sesion; al final\n"
           "decides si guardas resultados numericos. Responde con sinceridad.\n", LA_VERSION);
    la_aplicarGenerales(s);
    la_aplicarEquidad(s);
    la_aplicarNarrativa(s);
    la_aplicarMiniCAAS(s);
    la_aplicarMiniCDDQ(s);

    la_analizarSesion(s, m);
    la_resumenNarrativo(s);
    la_informeVocacional(s, m);
    la_guardarSiAutoriza(s);

    printf("\nEncuesta finalizada correctamente. Gracias por participar.\n");
    free(s);
    free(m);
    return 0;
}

void la_menuProgreso(void) {
    char entrada[64];
    printf("\nInforme de progreso: compara dos sesiones del MISMO estudiante.\n");
    la_leerTexto("Codigo de estudiante: ", entrada, sizeof entrada);
    la_recortarEspacios(entrada);
    for (char *p = entrada; *p; p++) *p = (char)toupper((unsigned char)*p);
    if (!la_idValido(entrada)) {
        printf("[!] Codigo no valido.\n");
        return;
    }
    LA_Registro *regs = malloc(LA_MAX_REGISTROS * sizeof *regs);
    if (regs == NULL) { printf("[!] Memoria insuficiente.\n"); return; }
    int omitidos = 0;
    int n = la_cargarHistorial(entrada, regs, LA_MAX_REGISTROS, &omitidos);
    if (n < 0) {
        printf("[!] No existe un expediente con ese codigo.\n");
    } else {
        if (omitidos > 0)
            printf("[!] Se omitieron %d fila(s) da adas o invalidas del expediente.\n", omitidos);
        if (n < 2) {
            printf("Este expediente tiene %d sesion(es) valida(s); se necesitan al menos 2.\n", n);
        } else {
            printf("\nSesiones disponibles:\n");
            for (int i = 0; i < n; i++)
                printf(" %2d. %s  [%s]  CAAS %.2f | CDDQ %.2f\n", i + 1,
                       regs[i].idSesion, regs[i].fecha, regs[i].caasTotal, regs[i].cddqTotal);
            int a = la_leerEntero("Numero de la sesion INICIAL: ", 1, n);
            int b = la_leerEntero("Numero de la sesion ACTUAL: ", 1, n);
            if (a == b) printf("[!] Elegiste la misma sesion: no habra cambios que comparar.\n");
            if (a > b) { int t = a; a = b; b = t; }
            la_informeProgreso(&regs[a - 1], &regs[b - 1]);
        }
    }
    free(regs);
}

void la_pantallaAcercaDe(void) {
    printf("\nORIENTAVIDA %s\n"
           "Prototipo de apoyo a la orientacion vocacional basado en el enfoque\n"
           "Life Design (Savickas), desarrollado a partir de la revision de 282\n"
           "investigaciones (formulario PRISMA 2020 de Laura Andrade).\n\n"
           "Componentes: entrevista narrativa, escalas EXPLORATORIAS de adaptabilidad\n"
           "y de dificultades de decision, motor lexico con reglas de negacion,\n"
           "explicabilidad por palabras clave y seguimiento longitudinal.\n\n"
           "Limitaciones: las escalas no estan validadas psicomotricamente, el motor\n"
           "no interpreta el significado completo de las narrativas y los pesos no\n"
           "tienen validacion empirica. No es un instrumento de diagnostico vocacional\n"
           "ni sustituye la entrevista profesional.\n", LA_VERSION);
}

/* ------------------------------------------------------------------ */
/* 10. AUTOPRUEBAS (./OrientaVida --test)                              */
/* ------------------------------------------------------------------ */

#define LA_CHEQUEAR(cond) do { total++; if (!(cond)) { fallos++; \
    printf("  [FALLO] %s (línea %d)\n", #cond, __LINE__); } } while (0)

int la_ejecutarAutopruebas(void) {
    int total = 0, fallos = 0, v = 0, neg = 0;
    double d = 0.0;
    char buf[128];
    LA_Tokens *tk = malloc(sizeof *tk);
    if (tk == NULL) return 1;

    /* convertirEntero / convertirDouble */
    LA_CHEQUEAR(la_convertirEntero("42", &v) && v == 42);
    LA_CHEQUEAR(la_convertirEntero("  7 \n", &v) && v == 7);
    LA_CHEQUEAR(!la_convertirEntero("15abc", &v));
    LA_CHEQUEAR(!la_convertirEntero("", &v));
    LA_CHEQUEAR(!la_convertirEntero("99999999999999", &v));
    LA_CHEQUEAR(la_convertirDouble("3.5", &d) && d == 3.5);
    LA_CHEQUEAR(!la_convertirDouble("3.5x", &d));
    LA_CHEQUEAR(!la_convertirDouble("nan", &d));

    /* normalizar */
    la_normalizar("AEIOU Nandu - ok", buf, sizeof buf);
    LA_CHEQUEAR(strstr(buf, "aeiou nandu") != NULL && strstr(buf, "ok") != NULL);

    /* idValido */
    LA_CHEQUEAR(la_idValido("EST-20261129-A1B2C3"));
    LA_CHEQUEAR(!la_idValido("../etc/passwd"));
    LA_CHEQUEAR(!la_idValido("ab"));

    /* motor: coincidencias por inicio de palabra */
    la_tokenizar("Me encanta el arte y ser creativo", tk);
    LA_CHEQUEAR(la_contarCoincidencias(tk, la_AREAS[2].claves, &neg) == 2);
    la_tokenizar("Vivo en una parte tranquila y soy optimista", tk);
    LA_CHEQUEAR(la_contarCoincidencias(tk, la_AREAS[2].claves, &neg) == 0);
    LA_CHEQUEAR(la_contarCoincidencias(tk, la_AREAS[5].claves, &neg) == 0);
    la_tokenizar("Me gusta ordenar mi cuarto y hacer listas", tk);
    LA_CHEQUEAR(la_contarCoincidencias(tk, la_AREAS[5].claves, &neg) >= 2);

    /* motor: negaciones */
    la_tokenizar("No me gusta programar, pero me interesa ayudar a las personas.", tk);
    LA_CHEQUEAR(la_contarCoincidencias(tk, la_AREAS[1].claves, &neg) == 0 && neg == 1);
    LA_CHEQUEAR(la_contarCoincidencias(tk, la_AREAS[3].claves, &neg) == 1);

    /* ranking estable */
    {
        double p[LA_N_AREAS] = {1, 5, 3, 5, 0, 2};
        int rk[LA_N_AREAS];
        la_ordenarRanking(p, rk);
        LA_CHEQUEAR(rk[0] == 1 && rk[1] == 3 && rk[2] == 2);
    }

    /* separarCampos con comillas y punto y coma interno */
    {
        char linea[64] = "a;\"b;\"\"c\"\"\";d";
        char *c[8];
        LA_CHEQUEAR(la_separarCampos(linea, c, 8) == 3);
        LA_CHEQUEAR(strcmp(c[0], "a") == 0 && strcmp(c[1], "b;\"c\"") == 0 && strcmp(c[2], "d") == 0);
        char mala[16] = "a;\"sin cierre";
        LA_CHEQUEAR(la_separarCampos(mala, c, 8) == -1);
    }

    /* persistencia: agregar (no sobrescribir) y leer de vuelta */
    {
        const char *id = "TEST-AUTOTEST";
        char ruta[96];
        LA_Registro r, *leidos = malloc(LA_MAX_REGISTROS * sizeof *leidos);
        int omit = 0;
        LA_CHEQUEAR(leidos != NULL);
        la_rutaHistorial(id, ruta, sizeof ruta);
        remove(ruta);
        memset(&r, 0, sizeof r);
        snprintf(r.idEstudiante, sizeof r.idEstudiante, "%s", id);
        snprintf(r.idSesion, sizeof r.idSesion, "%s-S001", id);
        snprintf(r.fecha, sizeof r.fecha, "2026-11-29 10:00:00");
        snprintf(r.grado, sizeof r.grado, "11°; \"A\"");
        r.edad = 16; r.consentimiento = 1;
        for (int i = 0; i < 4; i++) r.caas[i] = 3.0;
        r.caasTotal = 3.0;
        for (int i = 0; i < 3; i++) r.cddq[i] = 2.0;
        r.cddqTotal = 2.0;
        r.top[0] = 1; r.top[1] = 3; r.top[2] = -1;
        LA_CHEQUEAR(la_guardarRegistro(&r));
        snprintf(r.idSesion, sizeof r.idSesion, "%s-S002", id);
        LA_CHEQUEAR(la_guardarRegistro(&r));
        if (leidos != NULL) {
            int n = la_cargarHistorial(id, leidos, LA_MAX_REGISTROS, &omit);
            LA_CHEQUEAR(n == 2 && omit == 0);
            LA_CHEQUEAR(n == 2 && strcmp(leidos[0].grado, "11°; \"A\"") == 0);
            LA_CHEQUEAR(n == 2 && strcmp(leidos[1].idSesion, "TEST-AUTOTEST-S002") == 0);
            LA_CHEQUEAR(n == 2 && leidos[0].top[2] == -1);
        }
        r.caas[0] = 9.0;                     /* fuera de rango: no debe validar */
        LA_CHEQUEAR(!la_registroValido(&r, id));
        remove(ruta);
        free(leidos);
    }

    free(tk);
    printf("Autopruebas: %d/%d superadas.\n", total - fallos, total);
    return fallos == 0 ? 0 : 1;
}

/* ------------------------------------------------------------------ */
/* 11. PROGRAMA PRINCIPAL                                              */
/* ------------------------------------------------------------------ */

void la_ejecutar(void) {
    int opcion;
    do {
        printf("\n==================================================\n"
                 "   ORIENTAVIDA %s - MENU PRINCIPAL\n"
                 "==================================================\n"
                 " 1. Nueva entrevista y analisis vocacional\n"
                 " 2. Informe de progreso (comparar dos sesiones)\n"
                 " 3. Acerca de la aplicacion\n"
                 " 0. Volver al menu principal\n", LA_VERSION);
        opcion = la_leerEntero("Selecciona una opcion: ", 0, 3);
        if (opcion == 1)      la_nuevaEntrevista();
        else if (opcion == 2) la_menuProgreso();
        else if (opcion == 3) la_pantallaAcercaDe();
    } while (opcion != 0);
    printf("Hasta pronto. Tu proyecto de vida sigue en construccion.\n");
}


/* ========================================================================== */
/* PROGRAMA PRINCIPAL: MENÚ DE LA SUITE UNIFICADA                             */
/* ========================================================================== */

static void mostrarCreditos(void)
{
    printf("\nSUITE DE ORIENTACION VOCACIONAL (version unificada)\n"
           "\n"
           " 1) Proyecto de Vida con orientacion ... Jean Carlos Perafan\n"
           " 2) OrientaVida (entrevista narrativa)  Yohan y Joseph\n"
           "    (desde vivastrabajo.c, Vivas Ordo es Yosept Steven, U. del Cauca)\n"
           " 3) OrientaVida (Life Design) ........... Laura Andradey Marian Molano\n"
           "\n"
           "Los tres modulos son instrumentos EXPLORATORIOS de apoyo: no son un\n"
           "diagnostico y no reemplazan la conversacion con un orientador(a).\n"
           "Cada modulo guarda sus propios archivos de datos (con su consentimiento).\n");
}

int main(int argc, char *argv[])
{
    int opcion;

#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    srand((unsigned)time(NULL) ^ (unsigned)clock());

    if (argc > 1 && strcmp(argv[1], "--test") == 0)
        return la_ejecutarAutopruebas();

    for (;;) {
        if (!ov_leerEntero("\n==================================================\n"
                           "   ORIENTACION VOCACIONAL - MENU PRINCIPAL\n"
                           "==================================================\n"
                           " 1. Proyecto de Vida 2.1 con orientacion\n"
                           "    (intereses RIASEC, personalidad, simulaciones)\n"
                           " 2. OrientaVida+ (entrevista narrativa, informe y\n"
                           "    estadisticas para el orientador)\n"
                           " 3. OrientaVida Life Design (adaptabilidad, plan de\n"
                           "    accion y progreso entre sesiones)\n"
                           " 4. Acerca de / creditos\n"
                           " 0. Salir\n"
                           "Selecciona una opcion: ", 0, 4, &opcion))
            break;                       /* fin de la entrada: salir */
        if (opcion == 0) break;
        if (opcion == 1) pv_ejecutar();
        else if (opcion == 2) ov_ejecutar();
        else if (opcion == 3) la_ejecutar();
        else mostrarCreditos();
    }
    printf("\nHasta pronto. Gracias por usar la suite de orientacion vocacional.\n");
    return 0;
}
