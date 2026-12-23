/* core/src/hyq_run.c - main ask/feed loop with pre-request budget enforcement. */
#include "hyq/core.h"

#include <math.h>
#include <stdint.h>

int hyq_run(hyq_alg *alg, hyq_backend *backend, const hyq_budget *budget, hyq_cost *total) {
    hyq_cost acc;
    acc.circuits = 0;
    acc.shots = 0;
    acc.two_qubit_gates = 0;
    acc.seconds = 0.0;

    if (total != NULL) {
        *total = acc;
    }
    if (alg == NULL || backend == NULL) {
        return HYQ_E_ARG;
    }
    if (alg->abi != HYQ_ABI || backend->abi != HYQ_ABI) {
        return HYQ_E_ARG;
    }
    if (alg->next == NULL || alg->feed == NULL || backend->run == NULL) {
        return HYQ_E_ARG;
    }
    if (budget != NULL && (isnan(budget->max_seconds) || budget->max_seconds < 0.0)) {
        return HYQ_E_ARG;
    }

    for (;;) {
        const hyq_request *req = NULL;
        const hyq_reply *rep = NULL;
        hyq_cost qcost;
        size_t i;
        int s = alg->next(alg->self, &req);

        if (s == HYQ_DONE) {
            if (total != NULL) {
                *total = acc;
            }
            return HYQ_OK;
        }
        if (s < 0) {
            if (total != NULL) {
                *total = acc;
            }
            return s;
        }
        if (s != HYQ_NEED_DATA || req == NULL || (req->nitems > 0 && req->items == NULL)) {
            return HYQ_E_ARG;
        }

        qcost.circuits = 0;
        qcost.shots = 0;
        qcost.two_qubit_gates = 0;
        qcost.seconds = 0.0;

        if (backend->quote != NULL) {
            s = backend->quote(backend->self, req, &qcost);
            if (s < 0) {
                if (total != NULL) {
                    *total = acc;
                }
                return s;
            }
            if (!isfinite(qcost.seconds) || qcost.seconds < 0.0) {
                if (total != NULL) {
                    *total = acc;
                }
                return HYQ_E_BACKEND;
            }
        } else {
            qcost.circuits = (uint64_t)req->nitems;
            for (i = 0; i < req->nitems; ++i) {
                if (req->items[i].shots > UINT64_MAX - qcost.shots) {
                    if (total != NULL) {
                        *total = acc;
                    }
                    return (budget != NULL && budget->max_shots > 0) ? HYQ_E_BUDGET : HYQ_E_ARG;
                }
                qcost.shots += req->items[i].shots;
            }
        }

        /* Budget check stops the run BEFORE executing the request that would exceed it. */
        if (budget != NULL) {
            if (budget->max_circuits > 0 &&
                (qcost.circuits > budget->max_circuits || acc.circuits > budget->max_circuits - qcost.circuits)) {
                if (total != NULL) {
                    *total = acc;
                }
                return HYQ_E_BUDGET;
            }
            if (budget->max_shots > 0 &&
                (qcost.shots > budget->max_shots || acc.shots > budget->max_shots - qcost.shots)) {
                if (total != NULL) {
                    *total = acc;
                }
                return HYQ_E_BUDGET;
            }
            if (budget->max_seconds > 0.0 &&
                (acc.seconds >= budget->max_seconds || qcost.seconds > budget->max_seconds - acc.seconds)) {
                if (total != NULL) {
                    *total = acc;
                }
                return HYQ_E_BUDGET;
            }
        }

        s = backend->run(backend->self, req, &rep);
        if (s < 0) {
            if (total != NULL) {
                *total = acc;
            }
            return s;
        }
        if (rep == NULL || rep->request_id != req->id || rep->nitems != req->nitems) {
            if (total != NULL) {
                *total = acc;
            }
            return HYQ_E_BACKEND;
        }
        if (rep->nitems > 0 && rep->results == NULL) {
            if (total != NULL) {
                *total = acc;
            }
            return HYQ_E_BACKEND;
        }
        for (i = 0; i < rep->nitems; ++i) {
            if (rep->results[i].status < 0) {
                if (total != NULL) {
                    *total = acc;
                }
                return rep->results[i].status;
            }
        }

        if (!isfinite(rep->cost.seconds) || rep->cost.seconds < 0.0) {
            if (total != NULL) {
                *total = acc;
            }
            return HYQ_E_BACKEND;
        }
        if (rep->cost.circuits > UINT64_MAX - acc.circuits ||
            rep->cost.shots > UINT64_MAX - acc.shots ||
            rep->cost.two_qubit_gates > UINT64_MAX - acc.two_qubit_gates) {
            if (total != NULL) {
                *total = acc;
            }
            return HYQ_E_BACKEND;
        }
        acc.circuits += rep->cost.circuits;
        acc.shots += rep->cost.shots;
        acc.two_qubit_gates += rep->cost.two_qubit_gates;
        acc.seconds += rep->cost.seconds;
        if (!isfinite(acc.seconds)) {
            if (total != NULL) {
                *total = acc;
            }
            return HYQ_E_BACKEND;
        }
        if (total != NULL) {
            *total = acc;
        }
        if (budget != NULL) {
            if ((budget->max_circuits > 0 && acc.circuits > budget->max_circuits) ||
                (budget->max_shots > 0 && acc.shots > budget->max_shots) ||
                (budget->max_seconds > 0.0 && acc.seconds > budget->max_seconds)) {
                return HYQ_E_BUDGET;
            }
        }

        s = alg->feed(alg->self, rep);
        if (s < 0) {
            return s;
        }
    }
}
