#ifndef PUF_FN_H
#define PUF_FN_H

#ifdef PUF_GPU_ENV
#define PUF_FN __host__ __device__
#else
#define PUF_FN
#endif

#endif // PUF_FN_H