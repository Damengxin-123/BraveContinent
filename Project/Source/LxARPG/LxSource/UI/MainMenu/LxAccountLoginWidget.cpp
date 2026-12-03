#include "LxAccountLoginWidget.h"

#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"

void ULxAccountLoginWidget::NativeConstruct()
{
	Super::NativeConstruct();
	Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>() : nullptr;
	SignInButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SubmitLogin);
	if (TestSignInButton) TestSignInButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SubmitTestLogin);
	PasswordInput->SetIsPassword(true);
	PasswordInput->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::HandlePasswordCommitted);
	if (Account) Account->OnLoginChanged.AddUObject(this, &ThisClass::RefreshLoginStatus);
	RefreshLoginStatus();
}

void ULxAccountLoginWidget::NativeDestruct()
{
	if (Account) Account->OnLoginChanged.RemoveAll(this);
	Super::NativeDestruct();
}

void ULxAccountLoginWidget::SubmitLogin()
{
	if (!Account || Account->IsLoggingIn()) return;
	const FString Password = PasswordInput->GetText().ToString();
	PasswordInput->SetText(FText::GetEmpty());
	Account->Login(AccountInput->GetText().ToString(), Password);
}

void ULxAccountLoginWidget::SubmitTestLogin()
{
	if (!Account || !Account->IsTestLoginAvailable() || Account->IsLoggingIn() || Account->IsLoggedIn()) return;
	PasswordInput->SetText(FText::GetEmpty());
	Account->LoginForTesting();
}

void ULxAccountLoginWidget::HandlePasswordCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	if (CommitType == ETextCommit::OnEnter) SubmitLogin();
}

void ULxAccountLoginWidget::RefreshLoginStatus()
{
	const bool bCanSubmit = Account && !Account->IsLoggingIn() && !Account->IsLoggedIn();
	SignInButton->SetIsEnabled(bCanSubmit);
	if (TestSignInButton)
	{
		const bool bShowTestLogin = Account && Account->IsTestLoginAvailable();
		TestSignInButton->SetVisibility(bShowTestLogin ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		TestSignInButton->SetIsEnabled(bCanSubmit && bShowTestLogin);
	}
	StatusText->SetText(Account ? Account->GetLoginStatus() : FText::GetEmpty());
}
