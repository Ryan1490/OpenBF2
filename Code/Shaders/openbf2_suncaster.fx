// OpenBF2 engine shaders: draws the level into the sun's depth maps. docs/sun-shadows.md

// The engine finds the parameters of an effect that has no permutation file by their semantics.
float4x4 SunCasterMatrix : SunCasterMatrix;
texture SunCasterTexture : SunCasterTexture;
float4 SunCasterCut : SunCasterCut;     // least and most solid (xw), texels to look around, the steepest slope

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

// A model that stands in many places: the rows of the matrix that puts it at one of them.
struct InstanceIn
{
	float3 position : POSITION;
	float2 uv : TEXCOORD0;
	float4 across : TEXCOORD1;
	float4 up : TEXCOORD2;
	float4 along : TEXCOORD3;
};

VertexIn Placed(InstanceIn input)
{
	float4 position = float4(input.position, 1.0);
	VertexIn output;
	output.position = float3(dot(position, input.across), dot(position, input.up), dot(position, input.along));
	output.uv = input.uv;
	return output;
}

struct Solid
{
	float4 position : POSITION;
};

struct Cutout
{
	float4 position : POSITION;
	float3 uv : TEXCOORD0;                  // z: depth
	float2 place : TEXCOORD1;               // on the map, 0 to 1
};

Solid SolidVertex(VertexIn input)
{
	Solid output;
	output.position = mul(float4(input.position, 1.0), SunCasterMatrix);
	return output;
}

Solid SolidInstanceVertex(InstanceIn input)
{
	return SolidVertex(Placed(input));
}

float4 SolidPixel() : COLOR0
{
	return 1.0;
}

Cutout CutoutVertex(VertexIn input)
{
	Cutout output;
	output.position = mul(float4(input.position, 1.0), SunCasterMatrix);
	output.uv = float3(input.uv, output.position.z);
	output.place = output.position.xy * 0.5 + 0.5;
	return output;
}

Cutout CutoutInstanceVertex(InstanceIn input)
{
	return CutoutVertex(Placed(input));
}

float4 CutoutPixel(Cutout input) : COLOR0
{
	float slope = max(abs(ddx(input.uv.z)), abs(ddy(input.uv.z)));
	clip(SunCasterCut.z - slope);

	// The share of solid texels around: a crown gets an outline instead of the teeth of its leaves. The engine makes
	// a copy of a plant's texture whose smaller levels hold it (outlineOf), so that one read answers: a forest covers
	// the map many times over. The read mixes texels, which widens what it sees; 0.6 takes that off.
	float around = max(SunCasterCut.y * 0.6, 1.0);
	float solid = tex2Dgrad(CutoutMap, input.uv.xy, ddx(input.uv.xy) * around, ddy(input.uv.xy) * around).a;

	// Four texels in a square ask for four different shares. The filter that reads the map is a whole number of
	// such squares wide: it sees a soft edge and none of the pattern.
	float2 texel = floor(input.place / abs(float2(ddx(input.place.x), ddy(input.place.y))) + 0.5);
	float2 cell = fmod(texel, 2.0);
	float turn = cell.x == cell.y ? cell.x : 2.0 + cell.y;
	clip(solid - lerp(SunCasterCut.x, SunCasterCut.w, (turn + 0.5) / 4.0));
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

	// The same two for models drawn by instances.
	pass SolidInstances
	{
		CASTER_STATES
		VertexShader = compile vs_3_0 SolidInstanceVertex();
		PixelShader = compile ps_3_0 SolidPixel();
	}

	pass CutoutInstances
	{
		CASTER_STATES
		VertexShader = compile vs_3_0 CutoutInstanceVertex();
		PixelShader = compile ps_3_0 CutoutPixel();
	}
}
