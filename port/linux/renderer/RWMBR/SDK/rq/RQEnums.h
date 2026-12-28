#pragma once

enum RQBlendFactor {
  RBF_Zero,
  RBF_One,
  RBF_SrcColor,
  RBF_InvSrcColor,
  RBF_SrcAlpha,
  RBF_InvSrcAlpha,
  RBF_DstAlpha,
  RBF_InvDstAlpha,
  RBF_DstColor,
  RBF_InvDstColor,
};

enum RQDepthFunc {
  RDF_Never,
  RDF_Less,
  RDF_Equal,
  RDF_LEqual,
  RDF_Greater,
  RDF_NEqual,
  RDF_GEqual,
  RDF_Always,
};

// PC: the stencil operations, D3D9's D3DSTENCILOP (and RenderWare's
// RwStencilOperation) in the same order, from 0: the plain INCR and DECR wrap,
// the SAT ones clamp (rqStencilOp)
enum RQStencilOp {
  RSO_Keep,
  RSO_Zero,
  RSO_Replace,
  RSO_IncrSat,
  RSO_DecrSat,
  RSO_Invert,
  RSO_Incr,
  RSO_Decr,
};

enum RQCullMode {
  RCM_None,
  RCM_Front,
  RCM_Back,
  RCM_All,
};

enum RQDrawMode {
  RDM_Tris,
  RDM_TriStrip,
  RDM_TriFan,
  RDM_Quads,
  RDM_Lines,
  RDM_LineStrip,
};

enum RQCapability {
  RQC_Depth24,
  RQC_PackedDepthStencil,
  RQC_NonLinearZ,
  RQC_DXT,
  RQC_ATC,
  RQC_PVR,
  RQC_RenderRGBA8,
  RQC_Aniso,
  RQC_LowMemory,
  RQC_VertexState,
  RQC_BinningControl,
  RQC_AlphaTest,
  RQC_IsAdreno320,
  RQC_IsMali,
  RQC_SlowGPU,
  RQC_PS3,
  RQC_MAXCAP,
};

enum RQClearFlags {
  CC_Color = 1,
  CC_Depth,
  CC_Stencil = 4,
};

enum RQVertexAttributeType {
  VAT_Position,
  VAT_TexCoord,
  VAT_Normal,
  VAT_Color,
  VAT_BoneWeight,
  VAT_BoneIndices,
  VAT_Color2,
  // PC: the second texture coordinates, which PC's car pipeline's second env
  // map reads (D3D9's TEXCOORDINDEX 1, gl2toes2/ImplPCPipes.cpp)
  VAT_TexCoord1,
  VAT_MAX,
};

enum RQVertexAttributeFormat {
  VAF_Float,
  VAF_Byte,
  VAF_UByte,
  VAF_Short,
  VAF_UShort,
  VAF_CMP,
};

enum RQIndexBufferFormat {
  IBF_16bit,
  IBF_8bit,
};

enum RQWindingOrder {
  WO_CCW,
  WO_CW,
};
