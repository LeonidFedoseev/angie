#ifndef _NGX_CGROUP_H_INCLUDED_
#define _NGX_CGROUP_H_INCLUDED_

#include <ngx_config.h>
#include <ngx_core.h>

static ngx_int_t
ngx_cgroup_read_ll(u_char *path, off_t *val)
{
    ngx_fd_t   fd;
    ssize_t    n;
    u_char     buf[64], *p, *end;
    size_t     len;
    off_t      num;

    fd = ngx_open_file(path, NGX_FILE_RDONLY, NGX_FILE_OPEN, 0);
    if (fd == NGX_INVALID_FILE) {
        return NGX_ERROR;
    }

    n = ngx_read_fd(fd, buf, sizeof(buf) - 1);
    (void) ngx_close_file(fd);

    if (n <= 0) {
        return NGX_ERROR;
    }

    buf[n] = '\0';

    p = buf;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
        p++;
    }

    end = p;
    while (*end != '\0' && *end != ' ' && *end != '\t'
           && *end != '\n' && *end != '\r')
    {
        end++;
    }

    len = (size_t) (end - p);
    if (len == 0 || (len == 3 && ngx_strncmp(p, "max", 3) == 0)) {
        return NGX_ERROR;
    }

    num = ngx_atoof(p, len);
    if (num == NGX_ERROR || num <= 0) {
        return NGX_ERROR;
    }

    *val = num;

    return NGX_OK;
}

static ngx_int_t
ngx_cgroup_cpu_limit(ngx_int_t fallback)
{
    ngx_fd_t   fd, cfd;
    ssize_t    n, cn;
    u_char     buf[2048], cval[64];
    u_char     path[1060], p_path[1060];
    u_char    *line, *next, *c1, *c2, *ctrl, *cg, *qtok, *qend, *ptok, *pend;
    off_t      quota, period, cpus;

    if (fallback <= 0) {
        fallback = 1;
    }

    fd = ngx_open_file((u_char *) "/proc/self/cgroup", NGX_FILE_RDONLY,
                       NGX_FILE_OPEN, 0);
    if (fd == NGX_INVALID_FILE) {
        return fallback;
    }

    n = ngx_read_fd(fd, buf, sizeof(buf) - 1);
    (void) ngx_close_file(fd);

    if (n <= 0) {
        return fallback;
    }

    buf[n] = '\0';
    cpus = fallback;
    line = buf;

    while (*line != '\0') {
        next = (u_char *) ngx_strchr(line, '\n');
        if (next != NULL) {
            *next = '\0';
        }

        c1 = (u_char *) ngx_strchr(line, ':');
        if (c1 != NULL) {
            ctrl = c1 + 1;
            c2 = (u_char *) ngx_strchr(ctrl, ':');
            if (c2 != NULL) {
                *c2 = '\0';
                cg = c2 + 1;

                if (ctrl[0] == '\0' && cg[0] == '/') {
                    if (ngx_strcmp(cg, "/") == 0) {
                        ngx_snprintf(path, sizeof(path),
                                     "/sys/fs/cgroup/cpu.max%Z");
                    } else {
                        ngx_snprintf(path, sizeof(path),
                                     "/sys/fs/cgroup%s/cpu.max%Z", cg);
                    }

                    cfd = ngx_open_file(path, NGX_FILE_RDONLY, NGX_FILE_OPEN, 0);
                    if (cfd != NGX_INVALID_FILE) {
                        cn = ngx_read_fd(cfd, cval, sizeof(cval) - 1);
                        (void) ngx_close_file(cfd);

                        if (cn > 0) {
                            cval[cn] = '\0';

                            qtok = cval;
                            while (*qtok == ' ' || *qtok == '\t'
                                   || *qtok == '\n' || *qtok == '\r')
                            {
                                qtok++;
                            }

                            qend = qtok;
                            while (*qend != '\0' && *qend != ' '
                                   && *qend != '\t' && *qend != '\n'
                                   && *qend != '\r')
                            {
                                qend++;
                            }

                            if ((size_t) (qend - qtok) > 0
                                && !((size_t) (qend - qtok) == 3
                                     && ngx_strncmp(qtok, "max", 3) == 0))
                            {
                                quota = ngx_atoof(qtok, (size_t) (qend - qtok));

                                ptok = qend;
                                while (*ptok == ' ' || *ptok == '\t') {
                                    ptok++;
                                }

                                pend = ptok;
                                while (*pend != '\0' && *pend != ' '
                                       && *pend != '\t' && *pend != '\n'
                                       && *pend != '\r')
                                {
                                    pend++;
                                }

                                period = ngx_atoof(ptok,
                                                   (size_t) (pend - ptok));

                                if (quota != NGX_ERROR && quota > 0
                                    && period != NGX_ERROR && period > 0)
                                {
                                    cpus = (quota + period - 1) / period;
                                    break;
                                }
                            }
                        }
                    }

                } else if (ngx_strstr(ctrl, "cpu") != NULL && cg[0] == '/') {
                    ngx_snprintf(path, sizeof(path),
                                 "/sys/fs/cgroup/%s%s/cpu.cfs_quota_us%Z",
                                 ctrl, cg);
                    ngx_snprintf(p_path, sizeof(p_path),
                                 "/sys/fs/cgroup/%s%s/cpu.cfs_period_us%Z",
                                 ctrl, cg);

                    if (ngx_cgroup_read_ll(path, &quota) == NGX_OK
                        && ngx_cgroup_read_ll(p_path, &period) == NGX_OK)
                    {
                        cpus = (quota + period - 1) / period;
                        break;
                    }
                }
            }
        }

        if (next == NULL) {
            break;
        }
        line = next + 1;
    }

    if (cpus < 1) {
        cpus = 1;
    }

    if (cpus > fallback) {
        cpus = fallback;
    }

    return (ngx_int_t) cpus;
}

#endif /* _NGX_CGROUP_H_INCLUDED_ */
