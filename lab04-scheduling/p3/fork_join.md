# Fork-Join design

## Task division

The demo sums 13 integers with three workers. For worker `i`, the range
starts at `i * count / workers` and ends just before
`(i + 1) * count / workers`. Adjacent ranges share an endpoint, so every
element belongs to one worker, even when the input size is uneven.

## Worker creation

The main thread initializes one chunk descriptor per worker and starts its
thread with `pthread_create()`. It launches all three threads before joining
any of them. The input array is read-only and each worker writes its sum into
its own descriptor.

## Joining and result collection

The main thread calls `pthread_join()` once for each created thread. A
successful join ensures the worker has finished writing its partial sum.
The main thread reads each joined worker's sum and adds it to the total.
The expected partial sums are 10, 26, and 55. The program checks the total
against a sequential sum and prints 91 on success.

## Errors and cleanup

If thread creation fails, the main thread stops creating workers and joins
every thread it already started. If a join fails, it reports the error,
skips that partial result, and attempts the remaining joins. Either error
causes a nonzero exit. The input and descriptors stay in scope through the
join loop, and each successful join releases the associated thread resources.
