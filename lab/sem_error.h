#ifndef SEM_ERROR_H
#define SEM_ERROR_H

void sem_error_reset();
void sem_error_report(int type, int line, const char *msg);
int sem_error_count();

#endif
