#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

int main()
{
   pthread_spinlock_t lock;

   int val=0;

   pthread_spin_init(&lock, PTHREAD_PROCESS_PRIVATE);
   pthread_spin_lock(&lock);
   val++;
   pthread_spin_unlock(&lock);

   printf("val %5d\n", val);

   pthread_spin_destroy(&lock);
   return val != 1;
}
