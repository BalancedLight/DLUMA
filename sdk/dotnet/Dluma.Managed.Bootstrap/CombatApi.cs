using Dluma.Managed.Sdk;

namespace Dluma.Managed.Bootstrap;

internal sealed unsafe class CombatApi(NativeModContext context) : ICombatApi
{
    public event EventHandler<DlumaProjectileImpactEventArgs>? ProjectileImpact;

    public DlumaDamageResult DealDamage(DlumaDealDamageRequest request)
    {
        var active = context.RequireActive(16001);
        if (!active.Succeeded) return new(active, 0, 0, 0, 0);

        var input = new NativeDealDamageRequest
        {
            StructSize = (uint)sizeof(NativeDealDamageRequest),
            StructVersion = NativeConstants.StructVersion,
            Target = NativeConversions.ToNative(request.Target),
            Direction = ToNative(request.Direction),
            HealthDamage = request.HealthDamage,
            PhysicsDamage = request.PhysicsDamage,
            ImpactId = request.ImpactId,
        };
        var output = new NativeDamageResult
        {
            StructSize = (uint)sizeof(NativeDamageResult),
            StructVersion = NativeConstants.StructVersion,
        };
        var call = context.Bridge.Invoke(16001, ref input, ref output);
        return new(call, output.Affected, output.Blocked, output.Failed, output.Uncertain);
    }

    public DlumaDamageResult RadialDamage(DlumaRadialDamageRequest request)
    {
        var active = context.RequireActive(16002);
        if (!active.Succeeded) return new(active, 0, 0, 0, 0);

        var input = new NativeRadialDamageRequest
        {
            StructSize = (uint)sizeof(NativeRadialDamageRequest),
            StructVersion = NativeConstants.StructVersion,
            Origin = ToNative(request.Origin),
            Radius = request.Radius,
            HealthDamage = request.HealthDamage,
            PhysicsDamage = request.PhysicsDamage,
            EdgeHealthDamage = request.EdgeHealthDamage,
            EdgePhysicsDamage = request.EdgePhysicsDamage,
            KnockdownRadius = request.KnockdownRadius,
            ImpactId = request.ImpactId,
        };
        var output = new NativeDamageResult
        {
            StructSize = (uint)sizeof(NativeDamageResult),
            StructVersion = NativeConstants.StructVersion,
        };
        var call = context.Bridge.Invoke(16002, ref input, ref output);
        return new(call, output.Affected, output.Blocked, output.Failed, output.Uncertain);
    }

    public DlumaTokenResult OnProjectileImpact(DlumaEventSubscribeRequest request)
    {
        var active = context.RequireActive(16003);
        if (!active.Succeeded) return new(active, 0);

        using var name = new Utf8Lease(request.Name);
        var input = new NativeEventSubscribeRequest
        {
            StructSize = (uint)sizeof(NativeEventSubscribeRequest),
            StructVersion = NativeConstants.StructVersion,
            Name = name.View,
            CallbackId = request.CallbackId,
        };
        var output = new NativeTokenResult
        {
            StructSize = (uint)sizeof(NativeTokenResult),
            StructVersion = NativeConstants.StructVersion,
        };
        var call = context.Bridge.Invoke(16003, ref input, ref output);
        return new(call, output.Token);
    }

    internal void Dispatch(NativeProjectileImpactEventV1 value)
    {
        var impact = value.Impact;
        var copied = new DlumaProjectileImpact(
            impact.ImpactId,
            impact.MapGeneration,
            ToManaged(impact.Position),
            ToManaged(impact.Direction),
            NativeConversions.ToManaged(impact.Target),
            NativeUtf8.Read(impact.Projectile));
        ProjectileImpact?.Invoke(context,
            new DlumaProjectileImpactEventArgs(value.Base.CallbackId, value.Base.Token, copied));
    }

    private static NativeVec3 ToNative(DlumaVec3 value) =>
        new() { X = value.X, Y = value.Y, Z = value.Z };

    private static DlumaVec3 ToManaged(NativeVec3 value) => new(value.X, value.Y, value.Z);
}

