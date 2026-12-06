#pragma once
// Devolver al sistema la memoria libre del montón. Pintar con Direct2D por software y maquetar texto deja el montón
// crecido aunque se libere todo; se llama en momentos de calma (tras arrancar, tras guardar, al cerrar paneles).
void releaseFreeMemory();
