// How it feels to be in this body: footfall, breath, landings, a lean into the turn, a torch that trails the
// eye, and a heartbeat when there is not much left.
#include "CampusGame.h"
#include "CharlesWeather.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

void AStudentCharacter::TickFeel(float Dt)
{
    auto* GM = GetWorld()->GetAuthGameMode<ACampusGameMode>();
    auto* PC = Cast<APlayerController>(GetController());
    if (!GM || !PC) return;
    const float Now = GetWorld()->GetTimeSeconds();
    const float Pace = bSwimming ? 0.f : FMath::Clamp(float(GetVelocity().Size2D()) / 470.f, 0.f, 1.5f);
    const float Steady = 1 - .8f * AimAlpha;
    // Landing: the harder the fall, the deeper the knees go.
    if (GetCharacterMovement()->IsFalling()) Fallen = FMath::Max(Fallen, float(-GetVelocity().Z));
    else if (Fallen > 0)
    {
        if (Fallen > 260) { Dip = FMath::Min(20.f, Fallen * .021f); GM->Sound(TEXT("Step"), GetActorLocation(), .7f, .74f); }
        Fallen = 0;
    }
    Dip = FMath::FInterpTo(Dip, 0.f, Dt, 7.f);
    // The eye drops as each foot takes weight; breathing takes over at rest and grows with exhaustion.
    const float Tired = 1 - Energy / 100.f;
    const float Fall = (FMath::Abs(FMath::Sin(BobTime)) - 1) * 2.1f * Pace * Steady;
    const float Breath = FMath::Sin(Now * (1.3f + 1.9f * Tired)) * (.35f + 1.5f * Tired) * Steady;
    if (!bSwimming && Climb <= 0)
        Camera->SetRelativeLocation(FVector(0, FMath::Sin(BobTime) * .9f * Pace * Steady, 64 + Fall + Breath * .5f - Dip));
    // Lean into a strafe, and get knocked sideways by a hit.
    const float Side = float(FVector::DotProduct(GetVelocity(), GetActorRightVector())) / 470.f;
    const float Hit = DamageFeedback > 0 ? FMath::Sin(DamageFeedback * 24) * DamageFeedback * 9 : 0;
    const float Reel = Held > 0 ? FMath::Sin(Now * 21) * 2.6f : 0;
    Roll = FMath::FInterpTo(Roll, Side * 1.1f * Steady + FMath::Sin(BobTime) * .28f * Pace * Steady, Dt, 8.f);
    if (Health > 0)
    {
        FRotator View = PC->GetControlRotation();
        View.Roll = Roll + Hit + Reel;
        PC->SetControlRotation(View);
    }
    // The torch follows the eye a moment late, in a hand that is not quite steady.
    const FRotator Eye = Camera->GetComponentRotation();
    TorchAim = FMath::RInterpTo(TorchAim, Eye, Dt, 10.f);
    if (FMath::Abs(FMath::FindDeltaAngleDegrees(TorchAim.Yaw, Eye.Yaw)) > 40) TorchAim = Eye;
    const float Shake = .35f + 1.1f * Pace + .8f * Tired;
    Flashlight->SetWorldRotation(TorchAim + FRotator(FMath::PerlinNoise1D(Now * 1.7f) * Shake, FMath::PerlinNoise1D(Now * 1.3f + 40) * Shake, 0));
    const float Day = GM->Weather ? GM->Weather->Daylight : 1.f;
    const float Torch = []{ float V = 950; FParse::Value(FCommandLine::Get(), TEXT("Torch="), V); return V; }();
    Flashlight->SetIntensity(Torch * TorchPower);
    // The fill lights stand in for the sky on the infected, so they leave with it.
    const float Sky = FMath::SmoothStep(.05f, .6f, Day);
    Fill->SetIntensity(105.f * FMath::Lerp(.03f, 1.f, Sky));
    Bounce->SetIntensity(1680.f * FMath::Lerp(.012f, 1.f, Sky));
    // Your own heart, when it is nearly over.
    if (Health > 0 && Health < 40 && (HeartTimer -= Dt) <= 0)
    {
        HeartTimer = FMath::Lerp(.52f, .95f, Health / 40.f);
        GM->Score(TEXT("Heart"), FMath::Lerp(1.f, .35f, Health / 40.f));
    }
}
