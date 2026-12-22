/*
 * simul_ext.c - Simulador de un sistema de ficheros tipo ext muy simplificado.
 * Trabaja sobre particion.bin: 100 bloques de 512 bytes.
 *   bloque 0: superbloque     bloque 1: bytemaps
 *   bloque 2: lista de inodos bloque 3: directorio
 *   bloques 4 a 99: datos
 */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "cabeceras.h"

#define LONGITUD_COMANDO 100

/* Posicion de cada estructura dentro de la particion */
#define BLOQUE_SUPERBLOQUE 0
#define BLOQUE_BYTEMAPS    1
#define BLOQUE_INODOS      2
#define BLOQUE_DIRECTORIO  3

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

/* ---------------------------------------------------------------- */
/* Programa principal                                               */
/* ---------------------------------------------------------------- */

int main(void)
{
    char comando[LONGITUD_COMANDO];
    char orden[LONGITUD_COMANDO];
    char argumento1[LONGITUD_COMANDO];
    char argumento2[LONGITUD_COMANDO];

    EXT_SIMPLE_SUPERBLOCK ext_superblock;
    EXT_BYTE_MAPS ext_bytemaps;
    EXT_BLQ_INODOS ext_blq_inodos;
    EXT_ENTRADA_DIR directorio[MAX_FICHEROS];
    EXT_DATOS memdatos[MAX_BLOQUES_DATOS];
    EXT_DATOS datosfich[MAX_BLOQUES_PARTICION];
    int resultado;
    int grabardatos = 0;
    FILE *fent;

    /* Lectura del fichero completo de una sola vez */
    fent = fopen("particion.bin", "r+b");
    if (fent == NULL) {
        perror("ERROR: no se puede abrir particion.bin");
        return 1;
    }
    if (fread(datosfich, SIZE_BLOQUE, MAX_BLOQUES_PARTICION, fent) != MAX_BLOQUES_PARTICION) {
        fprintf(stderr, "ERROR: particion.bin no tiene el tamano esperado\n");
        fclose(fent);
        return 1;
    }

    /* Se reparte cada bloque en su estructura */
    memcpy(&ext_superblock, &datosfich[BLOQUE_SUPERBLOQUE], SIZE_BLOQUE);
    memcpy(&ext_bytemaps, &datosfich[BLOQUE_BYTEMAPS], SIZE_BLOQUE);
    memcpy(&ext_blq_inodos, &datosfich[BLOQUE_INODOS], SIZE_BLOQUE);
    /* El directorio ocupa 400 bytes, no el bloque entero: copiar 512
       escribiria fuera del array */
    memcpy(directorio, &datosfich[BLOQUE_DIRECTORIO], sizeof(directorio));
    memcpy(memdatos, &datosfich[PRIM_BLOQUE_DATOS], sizeof(memdatos));

    /* Bucle de tratamiento de comandos */
    for (;;) {
        do {
            printf(">> ");
            fflush(stdout);
            /* Si se acaba la entrada (Ctrl+D / Ctrl+Z) salimos con normalidad */
            if (fgets(comando, LONGITUD_COMANDO, stdin) == NULL)
                strcpy(comando, "salir\n");
        } while (ComprobarComando(comando, orden, argumento1, argumento2) != 0);

        /* Comandos de consulta: no modifican nada, no hay que grabar */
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

        /* Comandos que modifican: devuelven 0 si han ido bien */
        resultado = 0;
        if (strcmp(orden, "rename") == 0) {
            resultado = Renombrar(directorio, &ext_blq_inodos, argumento1, argumento2);
        } else if (strcmp(orden, "remove") == 0) {
            resultado = Borrar(directorio, &ext_blq_inodos, &ext_bytemaps,
                               &ext_superblock, argumento1, fent);
        } else if (strcmp(orden, "copy") == 0) {
            resultado = Copiar(directorio, &ext_blq_inodos, &ext_bytemaps,
                               &ext_superblock, memdatos, argumento1, argumento2, fent);
            /* copy es el unico comando que cambia bloques de datos */
            if (resultado == 0)
                grabardatos = 1;
        }
        if (resultado != 0)
            continue;

        /* Escritura de metadatos en rename, remove, copy y salir */
        Grabarinodosydirectorio(directorio, &ext_blq_inodos, fent);
        GrabarByteMaps(&ext_bytemaps, fent);
        GrabarSuperBloque(&ext_superblock, fent);
        if (grabardatos)
            GrabarDatos(memdatos, fent);
        grabardatos = 0;
        fflush(fent);

        if (strcmp(orden, "salir") == 0) {
            GrabarDatos(memdatos, fent);
            fclose(fent);
            return 0;
        }
    }
}

/* ---------------------------------------------------------------- */
/* Lectura de comandos                                              */
/* ---------------------------------------------------------------- */

/* Separa la linea en orden y argumentos y comprueba que sea valida.
   Devuelve 0 si se puede ejecutar y 1 si hay que volver a pedirla. */
int ComprobarComando(char *strcomando, char *orden, char *argumento1, char *argumento2)
{
    char *comandos[] = {"info", "bytemaps", "dir", "rename", "imprimir", "remove", "copy", "salir"};
    int numargs[]    = {0,      0,          0,     2,        1,          1,        2,      0};
    int total = sizeof(comandos) / sizeof(comandos[0]);
    int leidos, i, c;

    /* Linea demasiado larga: se descarta lo que queda en el teclado */
    if (strchr(strcomando, '\n') == NULL && strlen(strcomando) == LONGITUD_COMANDO - 1) {
        while ((c = getchar()) != '\n' && c != EOF)
            ;
        printf("ERROR: Comando demasiado largo\n");
        return 1;
    }

    orden[0] = argumento1[0] = argumento2[0] = '\0';
    leidos = sscanf(strcomando, "%s %s %s", orden, argumento1, argumento2);
    if (leidos < 1)
        return 1;               /* linea vacia */

    /* La orden vale en mayusculas o minusculas; los nombres de fichero no se tocan */
    for (i = 0; orden[i] != '\0'; i++)
        orden[i] = tolower((unsigned char)orden[i]);

    for (i = 0; i < total; i++) {
        if (strcmp(orden, comandos[i]) == 0) {
            if (leidos - 1 < numargs[i]) {
                printf("ERROR: %s necesita %d argumento(s)\n", orden, numargs[i]);
                return 1;
            }
            /* El nombre nuevo tiene que caber en la entrada del directorio */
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

/* ---------------------------------------------------------------- */
/* Consulta del superbloque y busqueda en el directorio             */
/* ---------------------------------------------------------------- */

/* Comando info */
void LeeSuperBloque(EXT_SIMPLE_SUPERBLOCK *psup)
{
    printf("Bloque %u Bytes\n", psup->s_block_size);
    printf("inodos particion = %u\n", psup->s_inodes_count);
    printf("inodos libres = %u\n", psup->s_free_inodes_count);
    printf("Bloques particion = %u\n", psup->s_blocks_count);
    printf("Bloques libres = %u\n", psup->s_free_blocks_count);
    printf("Primer bloque de datos = %u\n", psup->s_first_data_block);
}

/* Devuelve la posicion del fichero en el directorio, o -1 si no existe.
   Empieza en 1 porque la entrada 0 es el propio directorio ('.'). */
int BuscaFich(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos, char *nombre)
{
    int i;

    (void)inodos;               /* no hace falta para buscar por nombre */
    for (i = 1; i < MAX_FICHEROS; i++) {
        if (directorio[i].dir_inodo != NULL_INODO &&
            strcmp(directorio[i].dir_nfich, nombre) == 0)
            return i;
    }
    return -1;
}

/* ---------------------------------------------------------------- */
/* Escritura en particion.bin                                       */
/* ---------------------------------------------------------------- */

/* Escribe tam bytes al principio del bloque indicado */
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

/* ---------------------------------------------------------------- */
/* Comando copy                                                     */
/* ---------------------------------------------------------------- */

/* Copia un fichero con todos sus bloques. Devuelve 0 si va bien y -1 si no.
   Todo se comprueba antes de modificar nada, para no dejar copias a medias. */
int Copiar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
           EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
           EXT_DATOS *memdatos, char *nombreorigen, char *nombredestino, FILE *fich)
{
    EXT_SIMPLE_INODE *origen, *destino;
    int posorigen, entrada, inodo, bloque, i;
    unsigned int necesarios = 0;

    (void)fich;                 /* de grabar en disco se encarga el main */

    posorigen = BuscaFich(directorio, inodos, nombreorigen);
    if (posorigen == -1) {
        printf("ERROR: Fichero %s no encontrado\n", nombreorigen);
        return -1;
    }
    if (BuscaFich(directorio, inodos, nombredestino) != -1) {
        printf("ERROR: El fichero %s ya existe\n", nombredestino);
        return -1;
    }
    origen = &inodos->blq_inodos[directorio[posorigen].dir_inodo];

    /* Primera entrada libre del directorio y primer inodo libre */
    for (entrada = 1; entrada < MAX_FICHEROS; entrada++)
        if (directorio[entrada].dir_inodo == NULL_INODO)
            break;
    for (inodo = 0; inodo < MAX_INODOS; inodo++)
        if (ext_bytemaps->bmap_inodos[inodo] == 0)
            break;
    for (i = 0; i < MAX_NUMS_BLOQUE_INODO; i++)
        if (origen->i_nbloque[i] != NULL_BLOQUE)
            necesarios++;
    if (entrada == MAX_FICHEROS || inodo == MAX_INODOS ||
        necesarios > ext_superblock->s_free_blocks_count) {
        printf("ERROR: No hay espacio para copiar el fichero\n");
        return -1;
    }

    /* Inodo nuevo */
    destino = &inodos->blq_inodos[inodo];
    destino->size_fichero = origen->size_fichero;
    ext_bytemaps->bmap_inodos[inodo] = 1;
    ext_superblock->s_free_inodes_count--;

    /* Cada bloque del origen va al primer bloque libre, en el mismo orden */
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
        /* memdatos[0] es el bloque 4 de la particion */
        memcpy(&memdatos[bloque - PRIM_BLOQUE_DATOS],
               &memdatos[origen->i_nbloque[i] - PRIM_BLOQUE_DATOS], SIZE_BLOQUE);
    }

    /* Entrada nueva del directorio */
    strcpy(directorio[entrada].dir_nfich, nombredestino);
    directorio[entrada].dir_inodo = inodo;
    return 0;
}

/* ---------------------------------------------------------------- */
/* Pendiente: funciones de Valverde                                 */
/* ---------------------------------------------------------------- */

void Printbytemaps(EXT_BYTE_MAPS *ext_bytemaps)
{
    printf("PENDIENTE: bytemaps\n");
}

void Directorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos)
{
    printf("PENDIENTE: dir\n");
}

int Renombrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
              char *nombreantiguo, char *nombrenuevo)
{
    printf("PENDIENTE: rename\n");
    return -1;
}

int Imprimir(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
             EXT_DATOS *memdatos, char *nombre)
{
    printf("PENDIENTE: imprimir\n");
    return -1;
}

int Borrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
           EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
           char *nombre, FILE *fich)
{
    printf("PENDIENTE: remove\n");
    return -1;
}
