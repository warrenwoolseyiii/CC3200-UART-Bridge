#include "simplelink.h"

/* Wi-Fi is not used. These handlers exist only so the SimpleLink driver links.
 * The NONOS driver calls the sl_Provisioning_* hooks directly. */
_SlEventPropogationStatus_e sl_Provisioning_WlanEventHdl(SlWlanEvent_t *pWlanEvent)
{
    (void)pWlanEvent;
    return EVENT_PROPAGATION_CONTINUE;
}

_SlEventPropogationStatus_e sl_Provisioning_NetAppEventHdl(SlNetAppEvent_t *pNetAppEvent)
{
    (void)pNetAppEvent;
    return EVENT_PROPAGATION_CONTINUE;
}

_SlEventPropogationStatus_e sl_Provisioning_HttpServerEventHdl(SlHttpServerEvent_t *pHttpEvent,
                                                               SlHttpServerResponse_t *pHttpResponse)
{
    (void)pHttpEvent;
    (void)pHttpResponse;
    return EVENT_PROPAGATION_CONTINUE;
}

void SimpleLinkWlanEventHandler(SlWlanEvent_t *pWlanEvent)
{
    (void)pWlanEvent;
}

void SimpleLinkNetAppEventHandler(SlNetAppEvent_t *pNetAppEvent)
{
    (void)pNetAppEvent;
}

void SimpleLinkHttpServerCallback(SlHttpServerEvent_t *pHttpEvent,
                                  SlHttpServerResponse_t *pHttpResponse)
{
    (void)pHttpEvent;
    (void)pHttpResponse;
}

void SimpleLinkSockEventHandler(SlSockEvent_t *pSock)
{
    (void)pSock;
}

void SimpleLinkGeneralEventHandler(SlDeviceEvent_t *pDevEvent)
{
    (void)pDevEvent;
}
