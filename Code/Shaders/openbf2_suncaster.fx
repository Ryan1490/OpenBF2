// OpenBF2 engine shaders: draws the level into the sun's depth maps. docs/sun-shadows.md

// The engine finds the parameters of an effect that has no permutation file by their semantics.
float4x4 SunCasterMatrix : SunCasterMatrix;
texture SunCasterTexture : SunCasterTexture;

sampler CutoutMap = sampler_state
{
	Texture = (SunCasterTexture);
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = LINEAR;
	AddressU = WRAP;
	AddressV = WRAP;
};

struct VertexIn
{
	float3 position : POSITION;
	float2 uv : TEXCOORD0;
};

struct Solid
{
	float4 position : POSITION;
};

struct Cutout
{
	float4 position : POSITION;
	float2 uv : TEXCOORD0;
};

Solid SolidVertex(VertexIn input)
{
	Solid output;
	output.position = mul(float4(input.position, 1.0), SunCasterMatrix);
	return output;
}

float4 SolidPixel() : COLOR0
{
	return 1.0;
}

Cutout CutoutVertex(VertexIn input)
{
	Cutout output;
	output.position = mul(float4(input.position, 1.0), SunCasterMatrix);
	output.uv = input.uv;
	return output;
}

float4 CutoutPixel(Cutout input) : COLOR0
{
	clip(tex2D(CutoutMap, input.uv).a - 0.5);
	return 1.0;
}

// Walls are often drawn from one side only; both sides stop the light.
#define CASTER_STATES \
	CullMode = NONE; \
	ZEnable = TRUE; \
	ZWriteEnable = TRUE; \
	ZFunc = LESSEQUAL; \
	AlphaBlendEnable = FALSE; \
	AlphaTestEnable = FALSE; \
	StencilEnable = FALSE; \
	ScissorTestEnable = TRUE; \
	ColorWriteEnable = 0;

technique SunCaster
{
	pass Solid
	{
		CASTER_STATES
		VertexShader = compile vs_3_0 SolidVertex();
		PixelShader = compile ps_3_0 SolidPixel();
	}

	pass Cutout
	{
		CASTER_STATES
		VertexShader = compile vs_3_0 CutoutVertex();
		PixelShader = compile ps_3_0 CutoutPixel();
	}
}
