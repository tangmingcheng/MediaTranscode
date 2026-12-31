struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Vertex vertexMain(uint id : SV_VertexID)
{
    Vertex v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}

Texture2D<float> yPlane : register(t0);
Texture2D<float2> uvPlane : register(t1);
SamplerState linearClamp : register(s0);
cbuffer Conversion : register(b0) {
    float4 red;
    float4 green;
    float4 blue;
    float4 chromaOffset;
};

float4 pixelMain(Vertex v) : SV_Target
{
    float4 yuv = float4(yPlane.Sample(linearClamp, v.uv),
                        uvPlane.Sample(linearClamp, v.uv + chromaOffset.xy), 1);
    return float4(dot(red, yuv), dot(green, yuv), dot(blue, yuv), 1);
}
