// simul_ext.c - Simulador de un sistema de ficheros tipo ext muy simplificado.
// Trabajo sobre particion.bin, que tiene 100 bloques de 512 bytes:
//   bloque 0: superbloque       bloque 1: bytemaps
//   bloque 2: lista de inodos   bloque 3: directorio
//   bloques 4 a 99: datos

// ZONA DE INCLUSION DE LIBRERIAS
 
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "cabeceras.h"

// Maximo de caracteres que leo por linea
#define LONGITUD_COMANDO 100

// Bloque en el que esta cada estructura, para no usar numeros sueltos
#define BLOQUE_SUPERBLOQUE 0
#define BLOQUE_BYTEMAPS    1
#define BLOQUE_INODOS      2
#define BLOQUE_DIRECTORIO  3

// Declaro las funciones para poder usarlas en el main
void Printbytemaps(EXT_BYTE_MAPS *ext_bytemaps);
int ComprobarComando(char *strcomando, char *orden, char *argumento1, char *argumento2);
void LeeSuperBloque(EXT_SIMPLE_SUPERBLOCK *psup);
int BuscaFich(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
              char *nombre);
void Directorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos);
int Renombrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
              char *nombreantiguo, char *nombrenuevo);
int Imprimir(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
             EXT_DATOS *memdatos, char *nombre);
int Borrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
           EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
           char *nombre, FILE *fich);
int Copiar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
           EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
           EXT_DATOS *memdatos, char *nombreorigen, char *nombredestino, FILE *fich);
void Grabarinodosydirectorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos, FILE *fich);
void GrabarByteMaps(EXT_BYTE_MAPS *ext_bytemaps, FILE *fich);
void GrabarSuperBloque(EXT_SIMPLE_SUPERBLOCK *ext_superblock, FILE *fich);
void GrabarDatos(EXT_DATOS *memdatos, FILE *fich);




// ZONA DEL MAIN
int main(void)
{
    // Guardo la linea que se escribe y las partes en las que la separo
    char comando[LONGITUD_COMANDO];
    char orden[LONGITUD_COMANDO];
    char argumento1[LONGITUD_COMANDO];
    char argumento2[LONGITUD_COMANDO];

    // Copia en memoria de cada parte de la particion
    EXT_SIMPLE_SUPERBLOCK ext_superblock;
    EXT_BYTE_MAPS ext_bytemaps;
    EXT_BLQ_INODOS ext_blq_inodos;
    EXT_ENTRADA_DIR directorio[MAX_FICHEROS];
    EXT_DATOS memdatos[MAX_BLOQUES_DATOS];
    EXT_DATOS datosfich[MAX_BLOQUES_PARTICION];
    int resultado;
    int grabardatos = 0;        // la pongo a 1 cuando cambio bloques de datos
    FILE *fent;

    // Abro en r+b para poder leer y escribir sin borrar el contenido
    fent = fopen("particion.bin", "r+b");
    if (fent == NULL) {
        perror("ERROR: no se puede abrir particion.bin");
        return 1;
    }
    // Leo los 100 bloques de una vez y compruebo que no falte ninguno
    if (fread(datosfich, SIZE_BLOQUE, MAX_BLOQUES_PARTICION, fent) != MAX_BLOQUES_PARTICION) {
        fprintf(stderr, "ERROR: particion.bin no tiene el tamano esperado\n");
        fclose(fent);
        return 1;
    }

    // Reparto cada bloque en su estructura
    memcpy(&ext_superblock, &datosfich[BLOQUE_SUPERBLOQUE], SIZE_BLOQUE);
    memcpy(&ext_bytemaps, &datosfich[BLOQUE_BYTEMAPS], SIZE_BLOQUE);
    memcpy(&ext_blq_inodos, &datosfich[BLOQUE_INODOS], SIZE_BLOQUE);
    // El directorio ocupa 400 bytes: si copiara los 512 del bloque escribiria fuera del array
    memcpy(directorio, &datosfich[BLOQUE_DIRECTORIO], sizeof(directorio));
    memcpy(memdatos, &datosfich[PRIM_BLOQUE_DATOS], sizeof(memdatos));

    // Repito hasta que se escriba salir
    for (;;) {
        // Pido un comando hasta que me den uno valido
        do {
            printf(">> ");
            fflush(stdout);
            // Si se acaba la entrada (Ctrl+D / Ctrl+Z) lo trato como un salir
            if (fgets(comando, LONGITUD_COMANDO, stdin) == NULL)
                strcpy(comando, "salir\n");
        } while (ComprobarComando(comando, orden, argumento1, argumento2) != 0);

        // Estos comandos solo consultan, asi que vuelvo al prompt sin grabar nada
        if (strcmp(orden, "info") == 0) {
            LeeSuperBloque(&ext_superblock);
            continue;
        }
        if (strcmp(orden, "bytemaps") == 0) {
            Printbytemaps(&ext_bytemaps);
            continue;
        }
        if (strcmp(orden, "dir") == 0) {
            Directorio(directorio, &ext_blq_inodos);
            continue;
        }
        if (strcmp(orden, "imprimir") == 0) {
            Imprimir(directorio, &ext_blq_inodos, memdatos, argumento1);
            continue;
        }

        // Estos comandos modifican la particion y devuelven 0 si han ido bien
        resultado = 0;
        if (strcmp(orden, "rename") == 0) {
            resultado = Renombrar(directorio, &ext_blq_inodos, argumento1, argumento2);
        } else if (strcmp(orden, "remove") == 0) {
            resultado = Borrar(directorio, &ext_blq_inodos, &ext_bytemaps,
                               &ext_superblock, argumento1, fent);
        } else if (strcmp(orden, "copy") == 0) {
            resultado = Copiar(directorio, &ext_blq_inodos, &ext_bytemaps,
                               &ext_superblock, memdatos, argumento1, argumento2, fent);
            // copy es el unico que escribe bloques de datos, por eso lo marco
            if (resultado == 0)
                grabardatos = 1;
        }
        // Si ha fallado no grabo nada
        if (resultado != 0)
            continue;

        // Grabo los metadatos despues de rename, remove, copy y salir
        Grabarinodosydirectorio(directorio, &ext_blq_inodos, fent);
        GrabarByteMaps(&ext_bytemaps, fent);
        GrabarSuperBloque(&ext_superblock, fent);
        if (grabardatos)
            GrabarDatos(memdatos, fent);
        grabardatos = 0;
        fflush(fent);               // fuerzo la escritura en disco en este momento

        // Antes de terminar grabo tambien los datos y cierro el fichero
        if (strcmp(orden, "salir") == 0) {
            GrabarDatos(memdatos, fent);
            fclose(fent);
            return 0;
        }
    }
}


// ZONA DE EJECUCION DE LAS FUNCIONES


// Separo la linea en orden y argumentos y compruebo que sea valida.
// Devuelvo 0 si se puede ejecutar y 1 si hay que volver a pedirla.
int ComprobarComando(char *strcomando, char *orden, char *argumento1, char *argumento2)
{
    // Cada posicion de numargs dice cuantos argumentos necesita ese comando
    char *comandos[] = {"info", "bytemaps", "dir", "rename", "imprimir", "remove", "copy", "salir"};
    int numargs[]    = {0,      0,          0,     2,        1,          1,        2,      0};
    int total = sizeof(comandos) / sizeof(comandos[0]);
    int leidos, i, c;

    // Si la linea no cabe, descarto lo que sobra para que no se lea como otro comando
    if (strchr(strcomando, '\n') == NULL && strlen(strcomando) == LONGITUD_COMANDO - 1) {
        while ((c = getchar()) != '\n' && c != EOF)
            ;
        printf("ERROR: Comando demasiado largo\n");
        return 1;
    }

    // Vacio las cadenas para que no queden restos del comando anterior
    orden[0] = argumento1[0] = argumento2[0] = '\0';
    leidos = sscanf(strcomando, "%s %s %s", orden, argumento1, argumento2);
    if (leidos < 1)
        return 1;               // linea vacia

    // Paso la orden a minusculas; los nombres no los toco porque distinguen mayusculas
    for (i = 0; orden[i] != '\0'; i++)
        orden[i] = tolower((unsigned char)orden[i]);

    // Busco la orden en la lista y compruebo sus argumentos
    for (i = 0; i < total; i++) {
        if (strcmp(orden, comandos[i]) == 0) {
            if (leidos - 1 < numargs[i]) {
                printf("ERROR: %s necesita %d argumento(s)\n", orden, numargs[i]);
                return 1;
            }
            // Compruebo que el nombre nuevo quepa en la entrada del directorio
            if (numargs[i] == 2 && strlen(argumento2) >= LEN_NFICH) {
                printf("ERROR: El nombre no puede pasar de %d caracteres\n", LEN_NFICH - 1);
                return 1;
            }
            return 0;
        }
    }
    printf("ERROR: Comando ilegal [bytemaps,copy,dir,info,imprimir,rename,remove,salir]\n");
    return 1;
}


// Comando info: muestro los datos del superbloque
void LeeSuperBloque(EXT_SIMPLE_SUPERBLOCK *psup)
{
    printf("Bloque %u Bytes\n", psup->s_block_size);
    printf("inodos particion = %u\n", psup->s_inodes_count);
    printf("inodos libres = %u\n", psup->s_free_inodes_count);
    printf("Bloques particion = %u\n", psup->s_blocks_count);
    printf("Bloques libres = %u\n", psup->s_free_blocks_count);
    printf("Primer bloque de datos = %u\n", psup->s_first_data_block);
}

// Devuelvo la posicion del fichero en el directorio, o -1 si no existe.
// Empiezo en 1 porque la entrada 0 es el propio directorio ('.').
int BuscaFich(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos, char *nombre)
{
    int i;

    (void)inodos;               // no lo necesito para buscar por nombre
    for (i = 1; i < MAX_FICHEROS; i++) {
        // Me salto las entradas vacias
        if (directorio[i].dir_inodo != NULL_INODO &&
            strcmp(directorio[i].dir_nfich, nombre) == 0)
            return i;
    }
    return -1;
}


// Me coloco al principio del bloque indicado y escribo tam bytes.
// La uso en todas las funciones de grabar para no repetir codigo.
static void GrabarEnBloque(int bloque, void *datos, size_t tam, FILE *fich)
{
    if (fseek(fich, (long)bloque * SIZE_BLOQUE, SEEK_SET) != 0 ||
        fwrite(datos, 1, tam, fich) != tam)
        perror("ERROR: no se ha podido escribir en particion.bin");
}

void Grabarinodosydirectorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos, FILE *fich)
{
    GrabarEnBloque(BLOQUE_INODOS, inodos, SIZE_BLOQUE, fich);
    GrabarEnBloque(BLOQUE_DIRECTORIO, directorio, MAX_FICHEROS * sizeof(EXT_ENTRADA_DIR), fich);
}

void GrabarByteMaps(EXT_BYTE_MAPS *ext_bytemaps, FILE *fich)
{
    GrabarEnBloque(BLOQUE_BYTEMAPS, ext_bytemaps, SIZE_BLOQUE, fich);
}

void GrabarSuperBloque(EXT_SIMPLE_SUPERBLOCK *ext_superblock, FILE *fich)
{
    GrabarEnBloque(BLOQUE_SUPERBLOQUE, ext_superblock, SIZE_BLOQUE, fich);
}

void GrabarDatos(EXT_DATOS *memdatos, FILE *fich)
{
    GrabarEnBloque(PRIM_BLOQUE_DATOS, memdatos, MAX_BLOQUES_DATOS * SIZE_BLOQUE, fich);
}


// Comando copy: copio un fichero con todos sus bloques.
// Devuelvo 0 si va bien y -1 si no. Lo compruebo todo antes de modificar
// nada, para no dejar copias a medias.
int Copiar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
           EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
           EXT_DATOS *memdatos, char *nombreorigen, char *nombredestino, FILE *fich)
{
    EXT_SIMPLE_INODE *origen, *destino;
    int posorigen, entrada, inodo, bloque, i;
    unsigned int necesarios = 0;

    (void)fich;                 // no lo uso, porque grabo desde el main

    // El origen tiene que existir y el destino no
    posorigen = BuscaFich(directorio, inodos, nombreorigen);
    if (posorigen == -1) {
        printf("ERROR: Fichero %s no encontrado\n", nombreorigen);
        return -1;
    }
    if (BuscaFich(directorio, inodos, nombredestino) != -1) {
        printf("ERROR: El fichero %s ya existe\n", nombredestino);
        return -1;
    }
    // Llego al inodo del origen a traves de su entrada del directorio
    origen = &inodos->blq_inodos[directorio[posorigen].dir_inodo];

    // Busco la primera entrada libre del directorio y el primer inodo libre
    for (entrada = 1; entrada < MAX_FICHEROS; entrada++)
        if (directorio[entrada].dir_inodo == NULL_INODO)
            break;
    for (inodo = 0; inodo < MAX_INODOS; inodo++)
        if (ext_bytemaps->bmap_inodos[inodo] == 0)
            break;
    // Cuento cuantos bloques ocupa el origen para saber si caben
    for (i = 0; i < MAX_NUMS_BLOQUE_INODO; i++)
        if (origen->i_nbloque[i] != NULL_BLOQUE)
            necesarios++;
    if (entrada == MAX_FICHEROS || inodo == MAX_INODOS ||
        necesarios > ext_superblock->s_free_blocks_count) {
        printf("ERROR: No hay espacio para copiar el fichero\n");
        return -1;
    }

    // Preparo el inodo nuevo con el mismo tamano y lo marco como ocupado
    destino = &inodos->blq_inodos[inodo];
    destino->size_fichero = origen->size_fichero;
    ext_bytemaps->bmap_inodos[inodo] = 1;
    ext_superblock->s_free_inodes_count--;

    // Copio cada bloque del origen en el primero libre, respetando el orden
    bloque = PRIM_BLOQUE_DATOS;
    for (i = 0; i < MAX_NUMS_BLOQUE_INODO; i++) {
        destino->i_nbloque[i] = NULL_BLOQUE;
        if (origen->i_nbloque[i] == NULL_BLOQUE)
            continue;
        while (ext_bytemaps->bmap_bloques[bloque] != 0)
            bloque++;
        ext_bytemaps->bmap_bloques[bloque] = 1;
        ext_superblock->s_free_blocks_count--;
        destino->i_nbloque[i] = bloque;
        // Resto 4 porque memdatos[0] es el bloque 4 de la particion
        memcpy(&memdatos[bloque - PRIM_BLOQUE_DATOS],
               &memdatos[origen->i_nbloque[i] - PRIM_BLOQUE_DATOS], SIZE_BLOQUE);
    }

    // Creo la entrada del fichero nuevo en el directorio
    strcpy(directorio[entrada].dir_nfich, nombredestino);
    directorio[entrada].dir_inodo = inodo;
    return 0;
}


// Comando bytemaps: muestra los inodos y los primeros 25 bloques.
void Printbytemaps(EXT_BYTE_MAPS *ext_bytemaps)
{
    int i;

    // Muestra el estado de todos los inodos.
    printf("Inodos :");
    for (i = 0; i < MAX_INODOS; i++)
        printf(" %d", ext_bytemaps->bmap_inodos[i]);
    printf("\n");

    // Muestra el estado de los primeros 25 bloques.
    printf("Bloques [0-24] :");
    for (i = 0; i < 25; i++)
        printf(" %d", ext_bytemaps->bmap_bloques[i]);
    printf("\n");
}

//Comando dir: muestra los ficheros y los bloques que ocupan
void Directorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos)
{
    int i, j;
    EXT_SIMPLE_INODE *inodo;

    // Empieza en 1 para no mostrar la entrada especial del directorio.
    for (i = 1; i < MAX_FICHEROS; i++) {
        if (directorio[i].dir_inodo == NULL_INODO)
            continue;

        // Accede al inodo asociado al fichero.
        inodo = &inodos->blq_inodos[directorio[i].dir_inodo];

        printf("%-17s tamanio:%-8u inodo:%hu bloques:",
               directorio[i].dir_nfich, inodo->size_fichero,
               directorio[i].dir_inodo);

        // Muestra solo los numeros de bloque que estan asignados.
        for (j = 0; j < MAX_NUMS_BLOQUE_INODO; j++) {
            if (inodo->i_nbloque[j] != NULL_BLOQUE)
                printf(" %hu", inodo->i_nbloque[j]);
        }
        printf("\n");
    }
}

//Comando rename: cambia el nombre de un fichero
int Renombrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
              char *nombreantiguo, char *nombrenuevo)
{
    int posicion;

    // Comprueba que el fichero original existe.
    posicion = BuscaFich(directorio, inodos, nombreantiguo);
    if (posicion == -1) {
        printf("ERROR: Fichero %s no encontrado\n", nombreantiguo);
        return -1;
    }

    // Comprueba que el nombre nuevo no esta en uso.
    if (BuscaFich(directorio, inodos, nombrenuevo) != -1) {
        printf("ERROR: El fichero %s ya existe\n", nombrenuevo);
        return -1;
    }

    // Solo cambia el nombre en el directorio; el main guarda los cambios.
    strcpy(directorio[posicion].dir_nfich, nombrenuevo);

    return 0;
}

//Comando imprimir: muestra el contenido completo de un fichero
int Imprimir(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
             EXT_DATOS *memdatos, char *nombre)
{
    int posicion, i;
    unsigned short bloque;
    unsigned int copiados = 0;
    EXT_SIMPLE_INODE *inodo;
    char texto[MAX_NUMS_BLOQUE_INODO * SIZE_BLOQUE + 1];

    // Comprueba que el fichero existe.
    posicion = BuscaFich(directorio, inodos, nombre);
    if (posicion == -1) {
        printf("ERROR: Fichero %s no encontrado\n", nombre);
        return -1;
    }

    // Accede al inodo asociado al fichero.
    inodo = &inodos->blq_inodos[directorio[posicion].dir_inodo];

    // Recorre los bloques del fichero respetando su orden.
    for (i = 0; i < MAX_NUMS_BLOQUE_INODO; i++) {
        bloque = inodo->i_nbloque[i];

        if (bloque == NULL_BLOQUE)
            continue;

        // Comprueba que el bloque pertenece a la zona de datos.
        if (bloque < PRIM_BLOQUE_DATOS ||
            bloque >= MAX_BLOQUES_PARTICION) {
            printf("ERROR: Bloque de datos no valido\n");
            return -1;
        }

        // Copia el bloque en la siguiente posicion libre del texto.
        memcpy(texto + copiados,
               memdatos[bloque - PRIM_BLOQUE_DATOS].dato,
               SIZE_BLOQUE);

        copiados += SIZE_BLOQUE;
    }

    // Comprueba que el tamano indicado por el inodo sea valido.
    if (inodo->size_fichero > copiados) {
        printf("ERROR: Tamano del fichero no valido\n");
        return -1;
    }

    // Termina la cadena en el tamano real del fichero.
    texto[inodo->size_fichero] = '\0';

    puts(texto);

    return 0;
}

int Borrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
           EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
           char *nombre, FILE *fich)
{
      int posicion, i;
    unsigned short numinodo, bloque;
    EXT_SIMPLE_INODE *inodo;

    (void)fich; // La grabacion se realiza desde el main.

    // Comprueba que el fichero existe.
    posicion = BuscaFich(directorio, inodos, nombre);
    if (posicion == -1) {
        printf("ERROR: Fichero %s no encontrado\n", nombre);
        return -1;
    }

    // Obtiene el numero de inodo y accede a su contenido.
    numinodo = directorio[posicion].dir_inodo;
    inodo = &inodos->blq_inodos[numinodo];

    // Libera todos los bloques asignados al fichero.
    for (i = 0; i < MAX_NUMS_BLOQUE_INODO; i++) {
        bloque = inodo->i_nbloque[i];

        if (bloque == NULL_BLOQUE)
            continue;

        // Marca el bloque como libre y actualiza el superbloque.
        ext_bytemaps->bmap_bloques[bloque] = 0;
        ext_superblock->s_free_blocks_count++;

        // Elimina la referencia al bloque dentro del inodo.
        inodo->i_nbloque[i] = NULL_BLOQUE;
    }

    // Libera el inodo y actualiza el contador de inodos libres.
    inodo->size_fichero = 0;
    ext_bytemaps->bmap_inodos[numinodo] = 0;
    ext_superblock->s_free_inodes_count++;

    // Vacia la entrada correspondiente del directorio.
    memset(directorio[posicion].dir_nfich, 0, LEN_NFICH);
    directorio[posicion].dir_inodo = NULL_INODO;

    return 0;
}
