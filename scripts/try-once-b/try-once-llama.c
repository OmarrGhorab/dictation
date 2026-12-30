// For one run only: stands where llama-server.exe would, and starts the Python program that plays it.
#include <process.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
int main(int n, char **a) {
    const char *port = "0";
    for (int i = 1; i + 1 < n; i++) if (!strcmp(a[i], "--port")) port = a[i + 1];
    return (int)_spawnlp(_P_WAIT, "python", "python", getenv("TRY_LLAMA"), port, NULL);
}
