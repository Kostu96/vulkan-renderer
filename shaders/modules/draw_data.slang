struct DrawData {
    float4x4 model;
    uint material_index;
};

// The renderer passes each draw's index as firstInstance, so the instance index selects its DrawData.
[[vk::binding(1, 0)]]
StructuredBuffer<DrawData> draws;
