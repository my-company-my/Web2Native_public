// Web2Native para iOS: clases que se pueden usar desde código o desde un storyboard.
#pragma once
#import <UIKit/UIKit.h>
NS_ASSUME_NONNULL_BEGIN
/// Ejecuta una página dentro de cualquier vista. En un storyboard: customClass = W2NHostView.
@interface W2NHostView : UIView
@property(nonatomic, copy) IBInspectable NSString* packName;         ///< recurso .w2n del bundle, sin extensión ("app")
@property(nonatomic, copy, nullable) IBInspectable NSString* page;   ///< página inicial; nil usa la del manifiesto
- (nullable UIView*)viewForElementId:(NSString*)elementId;           ///< vista nativa del elemento con ese id
- (BOOL)evaluateJavaScript:(NSString*)source error:(NSString* _Nullable* _Nullable)error;
@end
/// Marcador de un elemento con id. Sirve para conectar un IBOutlet y ver su posición en Interface Builder.
@interface W2NElementView : UIView
@property(nonatomic, copy) IBInspectable NSString* elementId;
@property(nonatomic, readonly, nullable) UIView* nativeView;
@end
@interface W2NViewController : UIViewController
@property(nonatomic, copy, nullable) IBInspectable NSString* page;
@end
NS_ASSUME_NONNULL_END
