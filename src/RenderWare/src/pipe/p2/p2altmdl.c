#include <rwcore.h>

#include "p2core.h"

/* The file's common, a global with no value, which the linker lays out after
 * every file's .bss (c9bc40) */
RxExecutionContext _rxExecCtxGlobal;

void _rxPacketDestroy(RxPacket *packet);

/* Moves the clusters the next pipeline needs from the old packet into its own
   (Android's p2altmdl.cpp, with the cluster count read once per requirement as
   PC's asm does) */
static void rxPacketCrossPipelineAlignClusters(RxPacket *packet,
                                               RxPipeline *toPipeline,
                                               RxPacket *oldPacket) {
  RwUInt32 i, j;

  for (i = 0; i < toPipeline->numInputRequirements; i++) {
    RxPipelineRequiresCluster *reqdCluster = &toPipeline->inputRequirements[i];
    RwUInt32 numClusters = oldPacket->numClusters;

    for (j = 0; j < numClusters; j++) {
      if (oldPacket->clusters[j].clusterRef != NULL &&
          oldPacket->clusters[j].clusterRef->clusterRef ==
              reqdCluster->clusterDef) {
        break;
      }
    }

    if (j != numClusters && oldPacket->clusters[j].data != NULL) {
      packet->clusters[reqdCluster->slotIndex] = oldPacket->clusters[j];
      packet->clusters[reqdCluster->slotIndex].clusterRef =
          toPipeline->nodes[0].slotClusterRefs[reqdCluster->slotIndex];

      oldPacket->clusters[j].data = NULL;
    }
  }
}

void _rxEmbeddedPacketBetweenPipelines(RxPipeline *fromPipeline,
                                       RxPipeline *toPipeline) {
  if (fromPipeline->embeddedPacketState > rxPKST_UNUSED) {
    RxPacket *oldPacket = fromPipeline->embeddedPacket;
    RxPacket *newPacket = toPipeline->embeddedPacket;

    rxPacketCrossPipelineAlignClusters(newPacket, toPipeline, oldPacket);

    _rxPacketDestroy(oldPacket);

    newPacket->slotClusterRefs = toPipeline->nodes[0].slotClusterRefs;
    newPacket->inputToClusterSlot = toPipeline->nodes[0].inputToClusterSlot;
    newPacket->slotsContinue = toPipeline->nodes[0].slotsContinue;

    toPipeline->embeddedPacketState = rxPKST_PENDING;
  }
}

RxPipelineNode *_rxEmbeddedPacketBetweenNodes(RxPipeline *pipeline,
                                              RxPipelineNode *nodeFrom,
                                              RwUInt32 whichOutput) {
  RwUInt32 outputIndex = nodeFrom->outputs[whichOutput];

  if (outputIndex != (RwUInt32)-1) {
    RxPipelineNode *nodeTo = &pipeline->nodes[outputIndex];

    if (pipeline->embeddedPacketState > rxPKST_UNUSED) {
      RxPacket *packet = pipeline->embeddedPacket;
      RwUInt32 outputMask = 1 << whichOutput;

      /* slotsContinue[0] is every slot's mask ANDed (p2dep), slot n's mask is
         slotsContinue[n + 1]: unless this output carries every cluster on,
         reset the ones it doesn't */
      if (!(packet->slotsContinue[0] & outputMask)) {
        RwUInt32 n = packet->numClusters;

        do {
          if (!(packet->slotsContinue[n] & outputMask)) {
            RxCluster *cl = &packet->clusters[n - 1];

            if (cl->clusterRef != NULL) {
              if (cl->data != NULL && !(cl->flags & rxCLFLAGS_EXTERNAL)) {
                RxHeapFree(_rxHeapGlobal, cl->data);
              }
              /* flags and stride cleared as one word, as Android's */
              *(RwUInt32 *)&cl->flags = 0;
              cl->data = NULL;
              cl->numAlloced = 0;
              cl->numUsed = 0;
              cl->clusterRef = NULL;
            }
          }
        } while (--n);
      }

      packet->inputToClusterSlot = nodeTo->inputToClusterSlot;
      packet->slotsContinue = nodeTo->slotsContinue;
      packet->slotClusterRefs = nodeTo->slotClusterRefs;

      pipeline->embeddedPacketState = rxPKST_PENDING;
    }

    return nodeTo;
  }

  return NULL;
}

void _rxPacketDestroy(RxPacket *packet) {
  RxPipeline *pipeline;
  RwUInt32 n;
  RxCluster *cl;

  pipeline = packet->pipeline;
  pipeline->embeddedPacketState = rxPKST_UNUSED;

  n = packet->numClusters;
  cl = &packet->clusters[0];
  do {
    if (cl->clusterRef != NULL) {
      if (cl->data != NULL && !(cl->flags & rxCLFLAGS_EXTERNAL)) {
        RxHeapFree(_rxHeapGlobal, cl->data);
      }
      /* flags and stride cleared as one word, as Android's */
      *(RwUInt32 *)&cl->flags = 0;
      cl->data = NULL;
      cl->numAlloced = 0;
      cl->numUsed = 0;
      cl->clusterRef = NULL;
    }
    cl++;
  } while (--n);

  packet->flags = 0;
}
